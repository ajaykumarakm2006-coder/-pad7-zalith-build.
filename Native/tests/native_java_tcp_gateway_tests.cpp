#include "native/net/java_tcp_gateway.hpp"
#include "native/protocol/java_var_int.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace {

using native::net::JavaTcpGateway;
using native::net::JavaTcpGatewayConfig;
using native::net::JavaTcpGatewayCallbacks;
using native::net::ConnectionId;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

#ifdef _WIN32
using TestSocket = SOCKET;
constexpr TestSocket InvalidTestSocket = INVALID_SOCKET;
void closeTestSocket(TestSocket socket) { closesocket(socket); }
#else
using TestSocket = int;
constexpr TestSocket InvalidTestSocket = -1;
void closeTestSocket(TestSocket socket) { ::close(socket); }
#endif

class ClientRuntime final {
public:
    ClientRuntime() {
#ifdef _WIN32
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            throw std::runtime_error("test client WSAStartup failed");
        }
#endif
    }
    ~ClientRuntime() {
#ifdef _WIN32
        WSACleanup();
#endif
    }
};

void setTimeoutMs(TestSocket socket, unsigned long milliseconds) {
#ifdef _WIN32
    DWORD timeout = static_cast<DWORD>(milliseconds);
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
        reinterpret_cast<char const*>(&timeout), static_cast<int>(sizeof(timeout)));
#else
    timeval timeout{};
    timeout.tv_sec = static_cast<time_t>(milliseconds / 1000UL);
    timeout.tv_usec = static_cast<suseconds_t>((milliseconds % 1000UL) * 1000UL);
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
}

void setTimeout(TestSocket socket) { setTimeoutMs(socket, 2000UL); }

int sendBytes(TestSocket socket, std::span<std::uint8_t const> bytes) {
#ifdef _WIN32
    return ::send(socket, reinterpret_cast<char const*>(bytes.data()), static_cast<int>(bytes.size()), 0);
#else
    return static_cast<int>(::send(socket, bytes.data(), bytes.size(), 0));
#endif
}

int receiveBytes(TestSocket socket, std::uint8_t* bytes, std::size_t size) {
#ifdef _WIN32
    return ::recv(socket, reinterpret_cast<char*>(bytes), static_cast<int>(size), 0);
#else
    return static_cast<int>(::recv(socket, bytes, size, 0));
#endif
}

TestSocket connectClient(std::uint16_t port) {
    TestSocket socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(socket != InvalidTestSocket, "client socket creation failed");
    setTimeout(socket);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    check(inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) == 1, "invalid loopback address");
#ifdef _WIN32
    const int result = ::connect(socket, reinterpret_cast<sockaddr const*>(&address),
        static_cast<int>(sizeof(address)));
#else
    const int result = ::connect(socket, reinterpret_cast<sockaddr const*>(&address), sizeof(address));
#endif
    if (result != 0) {
        closeTestSocket(socket);
        throw std::runtime_error("test client failed to connect");
    }
    return socket;
}

std::vector<std::uint8_t> readFrame(TestSocket socket) {
    std::vector<std::uint8_t> payload;
    std::uint32_t length = 0U;
    unsigned int shift = 0U;
    bool complete = false;

    for (unsigned int i = 0; i < 5U; ++i) {
        std::uint8_t byte = 0U;
        const int got = receiveBytes(socket, &byte, 1U);
        check(got == 1, "client did not receive a complete frame prefix");
        if (i == 4U) {
            check((byte & 0xF0U) == 0U, "server returned invalid VarInt length");
        }
        length |= static_cast<std::uint32_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            complete = true;
            break;
        }
        shift += 7U;
    }

    check(complete && length > 0U && length <= 1024U, "server returned invalid frame size");
    payload.resize(length);
    std::size_t offset = 0U;
    while (offset < payload.size()) {
        const int got = receiveBytes(socket, payload.data() + offset, payload.size() - offset);
        check(got > 0, "client did not receive complete packet payload");
        offset += static_cast<std::size_t>(got);
    }
    return payload;
}

void testFragmentedJavaFrameRoundTrip() {
    JavaTcpGateway gateway;
    std::mutex mutex;
    std::condition_variable condition;
    std::vector<std::uint8_t> observed;
    ConnectionId observedConnection = 0U;

    JavaTcpGatewayCallbacks callbacks;
    callbacks.on_packet = [&](ConnectionId connection, std::span<std::uint8_t const> payload) {
        {
            std::lock_guard lock(mutex);
            observed.assign(payload.begin(), payload.end());
            observedConnection = connection;
        }
        condition.notify_all();
        return gateway.sendPacket(connection, payload);
    };

    JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 0U;
    config.tcp.max_connections = 4U;
    config.tcp.max_queued_bytes_per_connection = 4096U;
    config.tcp.max_queued_bytes_total = 16384U;
    config.sessions.max_sessions = 4U;
    config.sessions.max_frame_bytes = 1024U;
    config.sessions.max_input_chunk_bytes = 1024U;
    config.sessions.max_total_buffered_bytes = 4096U;

    std::string error;
    check(gateway.start(config, std::move(callbacks), error), "gateway start failed: " + error);

    ClientRuntime runtime;
    TestSocket client = connectClient(gateway.boundPort());

    const std::vector<std::uint8_t> payload{0x00U, 0x89U, 0x06U, 0x09U, 0x6CU, 0x6F, 0x63, 0x61, 0x6C, 0x68, 0x6F, 0x73, 0x74, 0x63, 0xDD, 0x01U};
    auto wire = native::protocol::encodeVarInt(static_cast<std::int32_t>(payload.size()));
    wire.insert(wire.end(), payload.begin(), payload.end());

    check(sendBytes(client, std::span<std::uint8_t const>(wire.data(), 1U)) == 1,
        "failed to send fragmented frame prefix");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    check(sendBytes(client, std::span<std::uint8_t const>(wire.data() + 1U, 2U)) == 2,
        "failed to send partial frame body");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    check(sendBytes(client, std::span<std::uint8_t const>(wire.data() + 3U, wire.size() - 3U)) ==
        static_cast<int>(wire.size() - 3U), "failed to send remaining frame");

    const auto echoed = readFrame(client);
    check(echoed == payload, "gateway did not preserve the Java handshake payload");
    check(observed == payload, "protocol session did not dispatch the handshake payload");

    {
        std::unique_lock lock(mutex);
        check(condition.wait_for(lock, std::chrono::seconds(2), [&] {
            return observed == payload && observedConnection != 0U;
        }), "gateway did not dispatch complete Java packet");
    }

    closeTestSocket(client);
    gateway.stop();
    check(!gateway.isRunning(), "gateway remained active after stop");
}


void testStatusQueryAndPingReply() {
    JavaTcpGateway gateway;
    JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 0U;
    config.tcp.max_connections = 2U;
    config.sessions.max_sessions = 2U;
    config.sessions.max_frame_bytes = 2048U;
    config.sessions.max_input_chunk_bytes = 2048U;
    config.sessions.max_total_buffered_bytes = 4096U;
    config.status_json = R"({"version":{"name":"Native test","protocol":777},"players":{"max":2,"online":0},"description":{"text":"Native status"}})";

    std::string error;
    check(gateway.start(config, {}, error), "status gateway start failed: " + error);

    ClientRuntime runtime;
    TestSocket client = connectClient(gateway.boundPort());

    const std::string address = "localhost";
    std::vector<std::uint8_t> handshake{0x00U, 0x89U, 0x06U, 0x09U};
    handshake.insert(handshake.end(), address.begin(), address.end());
    handshake.push_back(0x63U);
    handshake.push_back(0xDDU);
    handshake.push_back(0x01U);
    auto handshakeWire = native::protocol::encodeVarInt(static_cast<std::int32_t>(handshake.size()));
    handshakeWire.insert(handshakeWire.end(), handshake.begin(), handshake.end());
    check(sendBytes(client, handshakeWire) == static_cast<int>(handshakeWire.size()),
        "failed to send status handshake");

    const std::array<std::uint8_t, 1> statusRequest{0x00U};
    auto requestWire = native::protocol::encodeVarInt(1);
    requestWire.insert(requestWire.end(), statusRequest.begin(), statusRequest.end());
    check(sendBytes(client, requestWire) == static_cast<int>(requestWire.size()),
        "failed to send status request");

    const auto statusPacket = readFrame(client);
    check(statusPacket.size() > 2U && statusPacket[0] == 0x00U,
        "server status response packet ID is incorrect");
    std::size_t stringLengthOffset = 1U;
    const auto stringLength = native::protocol::decodeVarInt(
        std::span<std::uint8_t const>(statusPacket).subspan(stringLengthOffset)
    );
    check(stringLength.status == native::protocol::VarIntStatus::complete,
        "server status JSON length VarInt is malformed");
    stringLengthOffset += stringLength.bytes_consumed;
    check(stringLength.value >= 0 &&
        static_cast<std::size_t>(stringLength.value) == statusPacket.size() - stringLengthOffset,
        "server status JSON length does not match payload");
    const std::string responseJson(
        reinterpret_cast<char const*>(statusPacket.data() + stringLengthOffset),
        statusPacket.size() - stringLengthOffset
    );
    check(responseJson == config.status_json, "server status JSON body did not match configuration");

    const std::array<std::uint8_t, 9> pingPayload{
        0x01U, 0xDEU, 0xADU, 0xBEU, 0xEFU, 0x01U, 0x23U, 0x45U, 0x67U
    };
    auto pingWire = native::protocol::encodeVarInt(static_cast<std::int32_t>(pingPayload.size()));
    pingWire.insert(pingWire.end(), pingPayload.begin(), pingPayload.end());
    check(sendBytes(client, pingWire) == static_cast<int>(pingWire.size()),
        "failed to send status ping");

    const auto pingReply = readFrame(client);
    check(pingReply == std::vector<std::uint8_t>(pingPayload.begin(), pingPayload.end()),
        "status ping reply did not echo the original payload");

    closeTestSocket(client);
    gateway.stop();
}


void testLoginReceivesExplicitDisconnectReason() {
    JavaTcpGateway gateway;
    JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 0U;
    config.tcp.max_connections = 2U;
    config.sessions.max_sessions = 2U;
    config.sessions.max_frame_bytes = 2048U;
    config.sessions.max_input_chunk_bytes = 2048U;
    config.sessions.max_total_buffered_bytes = 4096U;

    std::string error;
    check(gateway.start(config, {}, error), "login-test gateway start failed: " + error);

    ClientRuntime runtime;
    TestSocket client = connectClient(gateway.boundPort());
    const std::string host = "localhost";
    std::vector<std::uint8_t> handshake{0x00U};
    const auto version = native::protocol::encodeVarInt(777);
    handshake.insert(handshake.end(), version.begin(), version.end());
    const auto hostLength = native::protocol::encodeVarInt(static_cast<std::int32_t>(host.size()));
    handshake.insert(handshake.end(), hostLength.begin(), hostLength.end());
    handshake.insert(handshake.end(), host.begin(), host.end());
    handshake.push_back(0x63U);
    handshake.push_back(0xDDU);
    handshake.push_back(0x02U);
    auto handshakeWire = native::protocol::encodeVarInt(static_cast<std::int32_t>(handshake.size()));
    handshakeWire.insert(handshakeWire.end(), handshake.begin(), handshake.end());
    check(sendBytes(client, handshakeWire) == static_cast<int>(handshakeWire.size()),
        "failed to send login handshake");

    const std::string playerName = "TestUser";
    std::vector<std::uint8_t> loginStart{0x00U};
    const auto nameLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(playerName.size())
    );
    loginStart.insert(loginStart.end(), nameLength.begin(), nameLength.end());
    loginStart.insert(loginStart.end(), playerName.begin(), playerName.end());
    // Login Start UUID bytes are opaque to this pre-authentication test parser.
    for (unsigned int i = 0U; i < 16U; ++i) {
        loginStart.push_back(static_cast<std::uint8_t>(i));
    }
    auto loginWire = native::protocol::encodeVarInt(static_cast<std::int32_t>(loginStart.size()));
    loginWire.insert(loginWire.end(), loginStart.begin(), loginStart.end());
    check(sendBytes(client, loginWire) == static_cast<int>(loginWire.size()),
        "failed to send Login Start");

    const auto response = readFrame(client);
    check(!response.empty() && response[0] == 0x00U,
        "server did not send Login Disconnect packet ID 0");
    const auto reasonLength = native::protocol::decodeVarInt(
        std::span<std::uint8_t const>(response).subspan(1U)
    );
    check(reasonLength.status == native::protocol::VarIntStatus::complete &&
        reasonLength.value >= 0,
        "Login Disconnect reason length is malformed");
    const std::size_t reasonOffset = 1U + reasonLength.bytes_consumed;
    check(static_cast<std::size_t>(reasonLength.value) == response.size() - reasonOffset,
        "Login Disconnect reason length does not match packet");
    const std::string reason(
        reinterpret_cast<char const*>(response.data() + reasonOffset),
        response.size() - reasonOffset
    );
    check(reason.find("status-only") != std::string::npos &&
        reason.find("not enabled yet") != std::string::npos,
        "Login Disconnect did not explain that gameplay is unavailable");

    closeTestSocket(client);
    gateway.stop();
}


void testLoginCanBeHandedToNativeAuthHandler() {
    JavaTcpGateway gateway;
    std::mutex mutex;
    std::condition_variable condition;
    bool loginSeen = false;
    bool protocolEventSeen = false;
    bool packetSeen = false;
    ConnectionId loginConnection = 0U;
    std::string loginName;
    std::array<std::uint8_t, 16> loginUuid{};

    JavaTcpGatewayCallbacks callbacks;
    callbacks.on_login_start = [&](ConnectionId connection,
                                   native::protocol::JavaProtocolResult const& event) {
        std::lock_guard lock(mutex);
        loginConnection = connection;
        loginName = event.login_username;
        loginUuid = event.login_uuid;
        loginSeen = true;
        condition.notify_all();
        return true;
    };
    callbacks.on_protocol_event = [&](ConnectionId connection,
                                      native::protocol::JavaProtocolResult const& event) {
        if (event.event == native::protocol::JavaProtocolEvent::login_start) {
            std::lock_guard lock(mutex);
            protocolEventSeen = connection == loginConnection;
            condition.notify_all();
        }
        return true;
    };
    callbacks.on_packet = [&](ConnectionId connection, std::span<std::uint8_t const> payload) {
        if (!payload.empty() && payload[0] == 0x00U) {
            std::lock_guard lock(mutex);
            packetSeen = connection == loginConnection;
            condition.notify_all();
        }
        return true;
    };

    JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 0U;
    config.tcp.max_connections = 2U;
    config.sessions.max_sessions = 2U;
    config.sessions.max_frame_bytes = 2048U;
    config.sessions.max_input_chunk_bytes = 2048U;
    config.sessions.max_total_buffered_bytes = 4096U;

    std::string error;
    check(gateway.start(config, std::move(callbacks), error),
        "login-handoff gateway start failed: " + error);

    ClientRuntime runtime;
    TestSocket client = connectClient(gateway.boundPort());

    const std::string host = "localhost";
    std::vector<std::uint8_t> handshake{0x00U};
    const auto version = native::protocol::encodeVarInt(777);
    handshake.insert(handshake.end(), version.begin(), version.end());
    const auto hostLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(host.size())
    );
    handshake.insert(handshake.end(), hostLength.begin(), hostLength.end());
    handshake.insert(handshake.end(), host.begin(), host.end());
    handshake.push_back(0x63U);
    handshake.push_back(0xDDU);
    handshake.push_back(0x02U);
    auto handshakeWire = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(handshake.size())
    );
    handshakeWire.insert(handshakeWire.end(), handshake.begin(), handshake.end());
    check(sendBytes(client, handshakeWire) == static_cast<int>(handshakeWire.size()),
        "failed to send Login handshake");

    const std::string playerName = "NativeAuthTest";
    std::vector<std::uint8_t> loginStart{0x00U};
    const auto nameLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(playerName.size())
    );
    loginStart.insert(loginStart.end(), nameLength.begin(), nameLength.end());
    loginStart.insert(loginStart.end(), playerName.begin(), playerName.end());
    std::array<std::uint8_t, 16> expectedUuid{};
    for (std::size_t i = 0U; i < expectedUuid.size(); ++i) {
        expectedUuid[i] = static_cast<std::uint8_t>(i + 1U);
        loginStart.push_back(expectedUuid[i]);
    }
    auto loginWire = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(loginStart.size())
    );
    loginWire.insert(loginWire.end(), loginStart.begin(), loginStart.end());
    check(sendBytes(client, loginWire) == static_cast<int>(loginWire.size()),
        "failed to send Login Start");

    {
        std::unique_lock lock(mutex);
        check(condition.wait_for(lock, std::chrono::seconds(2), [&] {
            return loginSeen && protocolEventSeen && packetSeen;
        }), "Native authentication handler did not receive Login Start");
        check(loginName == playerName, "login handoff changed the username");
        check(loginUuid == expectedUuid, "login handoff changed the UUID bytes");
        check(loginConnection != 0U, "login handoff supplied an invalid connection ID");
    }

    // A true handoff must keep the socket alive and must not enqueue the
    // status-only Login Disconnect. A short receive timeout is the expected result.
    setTimeoutMs(client, 250UL);
    std::uint8_t unexpected = 0U;
    const int receiveResult = receiveBytes(client, &unexpected, 1U);
    check(receiveResult < 0,
        "gateway closed or sent a default disconnect after accepted login handoff");

    closeTestSocket(client);
    gateway.stop();
}

void testMalformedFrameIsDisconnected() {
    JavaTcpGateway gateway;
    JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 0U;
    config.tcp.max_connections = 2U;
    config.sessions.max_sessions = 2U;
    config.sessions.max_frame_bytes = 128U;
    config.sessions.max_input_chunk_bytes = 128U;
    config.sessions.max_total_buffered_bytes = 256U;
    config.status_json = R"({"version":{"name":"Native test","protocol":0}})";

    std::string error;
    check(gateway.start(config, {}, error), "malformed-frame gateway start failed: " + error);

    ClientRuntime runtime;
    TestSocket client = connectClient(gateway.boundPort());
    const std::array<std::uint8_t, 1> emptyFrame{0x00U};
    check(sendBytes(client, emptyFrame) == 1, "failed to send malformed frame");

    std::uint8_t byte = 0U;
    const int result = receiveBytes(client, &byte, 1U);
    check(result == 0, "gateway did not close malformed-frame client");

    closeTestSocket(client);
    gateway.stop();
}

} // namespace

int main() {
    try {
        testFragmentedJavaFrameRoundTrip();
        testMalformedFrameIsDisconnected();
        testStatusQueryAndPingReply();
        testLoginReceivesExplicitDisconnectReason();
        testLoginCanBeHandedToNativeAuthHandler();
        std::cout << "Native Java TCP gateway tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Java TCP gateway tests failed: " << error.what() << '\n';
        return 1;
    }
}
