#include "mod/JavaStatusListener.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace native_java_gateway {
namespace {

constexpr char          kBindAddress[] = "127.0.0.1";
constexpr unsigned short kPort          = 25578;
constexpr std::size_t   kMaxFrameSize   = 8192;

void appendVarInt(std::vector<std::uint8_t>& out, std::uint32_t value) {
    do {
        auto part = static_cast<std::uint8_t>(value & 0x7Fu);
        value >>= 7u;
        if (value != 0) {
            part |= 0x80u;
        }
        out.push_back(part);
    } while (value != 0);
}

bool readVarInt(std::vector<std::uint8_t> const& data, std::size_t& offset, std::uint32_t& value) {
    value = 0;
    for (unsigned int i = 0; i < 5; ++i) {
        if (offset >= data.size()) {
            return false;
        }
        const auto byte = data[offset++];
        value |= static_cast<std::uint32_t>(byte & 0x7Fu) << (7u * i);
        if ((byte & 0x80u) == 0) {
            return true;
        }
    }
    return false;
}

bool recvExact(SOCKET socket, std::uint8_t* destination, std::size_t size) {
    std::size_t received = 0;
    while (received < size) {
        const int count = recv(
            socket,
            reinterpret_cast<char*>(destination + received),
            static_cast<int>(size - received),
            0
        );
        if (count <= 0) {
            return false;
        }
        received += static_cast<std::size_t>(count);
    }
    return true;
}

bool sendExact(SOCKET socket, std::uint8_t const* source, std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const int count = send(
            socket,
            reinterpret_cast<char const*>(source + sent),
            static_cast<int>(size - sent),
            0
        );
        if (count <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(count);
    }
    return true;
}

bool readFrame(SOCKET socket, std::vector<std::uint8_t>& packet) {
    std::uint32_t length = 0;
    unsigned int  shift  = 0;

    for (unsigned int i = 0; i < 5; ++i) {
        std::uint8_t byte{};
        if (!recvExact(socket, &byte, 1)) {
            return false;
        }

        length |= static_cast<std::uint32_t>(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0) {
            if (length == 0 || length > kMaxFrameSize) {
                return false;
            }
            packet.resize(length);
            return recvExact(socket, packet.data(), packet.size());
        }
        shift += 7;
    }
    return false;
}

bool sendFrame(SOCKET socket, std::vector<std::uint8_t> const& packet) {
    if (packet.empty() || packet.size() > kMaxFrameSize) {
        return false;
    }

    std::vector<std::uint8_t> frame;
    frame.reserve(packet.size() + 5);
    appendVarInt(frame, static_cast<std::uint32_t>(packet.size()));
    frame.insert(frame.end(), packet.begin(), packet.end());
    return sendExact(socket, frame.data(), frame.size());
}

bool readProtocolString(std::vector<std::uint8_t> const& data, std::size_t& offset, std::string& value) {
    std::uint32_t length{};
    if (!readVarInt(data, offset, length) || length > 255 || offset + length > data.size()) {
        return false;
    }
    value.assign(reinterpret_cast<char const*>(data.data() + offset), length);
    offset += length;
    return true;
}

bool handleStatus(SOCKET client, std::uint32_t protocolVersion) {
    std::vector<std::uint8_t> packet;
    if (!readFrame(client, packet)) {
        return false;
    }

    std::size_t offset = 0;
    std::uint32_t packetId{};
    if (!readVarInt(packet, offset, packetId) || packetId != 0 || offset != packet.size()) {
        return false;
    }

    // This is deliberately a protocol-status endpoint only. It does not claim
    // that Java gameplay/login has been translated yet.
    const std::string json =
        "{\"version\":{\"name\":\"Native BDS Gateway prototype\",\"protocol\":"
        + std::to_string(protocolVersion)
        + "},\"players\":{\"max\":10,\"online\":0,\"sample\":[]},"
          "\"description\":{\"text\":\"Native BDS Java gateway test - status stage only\"}}";

    std::vector<std::uint8_t> response;
    appendVarInt(response, 0);
    appendVarInt(response, static_cast<std::uint32_t>(json.size()));
    response.insert(response.end(), json.begin(), json.end());
    if (!sendFrame(client, response)) {
        return false;
    }

    // Optional ping: echo the payload exactly as received.
    if (!readFrame(client, packet)) {
        return true;
    }
    offset = 0;
    if (!readVarInt(packet, offset, packetId) || packetId != 1 || packet.size() - offset != 8) {
        return false;
    }

    response.clear();
    appendVarInt(response, 1);
    response.insert(response.end(), packet.begin() + static_cast<std::ptrdiff_t>(offset), packet.end());
    return sendFrame(client, response);
}

void sendLoginStageNotice(SOCKET client) {
    // Java login-disconnect packet (packet id 0 in the login state).
    const std::string reason =
        "{\"text\":\"Native BDS gateway prototype: Java login translation is not implemented yet.\"}";
    std::vector<std::uint8_t> response;
    appendVarInt(response, 0);
    appendVarInt(response, static_cast<std::uint32_t>(reason.size()));
    response.insert(response.end(), reason.begin(), reason.end());
    (void)sendFrame(client, response);
}

} // namespace

JavaStatusListener::JavaStatusListener(ll::mod::NativeMod& mod) : mMod(mod) {}

JavaStatusListener::~JavaStatusListener() { stop(); }

bool JavaStatusListener::start() {
    if (mThread.joinable()) {
        return true;
    }
    mThread = std::jthread([this](std::stop_token token) { run(token); });
    return true;
}

void JavaStatusListener::stop() {
    if (!mThread.joinable()) {
        return;
    }
    mThread.request_stop();
    mThread.join();
}

void JavaStatusListener::run(std::stop_token token) {
    WSADATA wsaData{};
    const int startupResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (startupResult != 0) {
        mMod.getLogger().error("Java status listener: WSAStartup failed ({})", startupResult);
        return;
    }

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        mMod.getLogger().error("Java status listener: socket() failed ({})", WSAGetLastError());
        WSACleanup();
        return;
    }

    BOOL reuseAddress = TRUE;
    (void)setsockopt(listener, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<char const*>(&reuseAddress), sizeof(reuseAddress));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port   = htons(kPort);
    if (InetPtonA(AF_INET, kBindAddress, &address.sin_addr) != 1) {
        mMod.getLogger().error("Java status listener: invalid bind address");
        closesocket(listener);
        WSACleanup();
        return;
    }

    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
        mMod.getLogger().error("Java status listener: bind {}:{} failed ({})",
                               kBindAddress, kPort, WSAGetLastError());
        closesocket(listener);
        WSACleanup();
        return;
    }

    if (listen(listener, SOMAXCONN) == SOCKET_ERROR) {
        mMod.getLogger().error("Java status listener: listen() failed ({})", WSAGetLastError());
        closesocket(listener);
        WSACleanup();
        return;
    }

    mMod.getLogger().info("Java status listener active on {}:{} (loopback-only, status stage)",
                          kBindAddress, kPort);

    while (!token.stop_requested()) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(listener, &readSet);
        timeval timeout{0, 250000};
        const int ready = select(0, &readSet, nullptr, nullptr, &timeout);
        if (ready == SOCKET_ERROR) {
            if (!token.stop_requested()) {
                mMod.getLogger().error("Java status listener: select() failed ({})", WSAGetLastError());
            }
            break;
        }
        if (ready == 0) {
            continue;
        }

        sockaddr_in clientAddress{};
        int clientAddressLength = sizeof(clientAddress);
        SOCKET client = accept(listener, reinterpret_cast<sockaddr*>(&clientAddress), &clientAddressLength);
        if (client == INVALID_SOCKET) {
            if (!token.stop_requested()) {
                mMod.getLogger().warn("Java status listener: accept() failed ({})", WSAGetLastError());
            }
            continue;
        }

        DWORD timeoutMs = 2000;
        (void)setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
                         reinterpret_cast<char const*>(&timeoutMs), sizeof(timeoutMs));
        (void)setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
                         reinterpret_cast<char const*>(&timeoutMs), sizeof(timeoutMs));

        std::vector<std::uint8_t> packet;
        if (readFrame(client, packet)) {
            std::size_t offset = 0;
            std::uint32_t packetId{};
            std::uint32_t protocolVersion{};
            std::string serverAddress;
            bool handshakeOk = readVarInt(packet, offset, packetId) && packetId == 0
                && readVarInt(packet, offset, protocolVersion)
                && readProtocolString(packet, offset, serverAddress)
                && offset + 2 <= packet.size();

            if (handshakeOk) {
                offset += 2; // unsigned big-endian server port
                std::uint32_t nextState{};
                handshakeOk = readVarInt(packet, offset, nextState) && offset == packet.size();

                if (handshakeOk && nextState == 1) {
                    mMod.getLogger().info("Java status handshake from {}", serverAddress);
                    (void)handleStatus(client, protocolVersion);
                } else if (handshakeOk && nextState == 2) {
                    mMod.getLogger().info("Java login handshake from {}; login translation is not enabled",
                                          serverAddress);
                    sendLoginStageNotice(client);
                }
            }
        }

        shutdown(client, SD_BOTH);
        closesocket(client);
    }

    shutdown(listener, SD_BOTH);
    closesocket(listener);
    WSACleanup();
    mMod.getLogger().info("Java status listener stopped");
}

} // namespace native_java_gateway
