#include "native/net/tcp_server.hpp"

#include <array>
#include <atomic>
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

using native::net::TcpServer;
using native::net::TcpServerConfig;
using native::net::TcpServerCallbacks;
using native::net::DisconnectReason;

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

void setReceiveTimeout(TestSocket socket) {
#ifdef _WIN32
    DWORD timeout = 2000;
    setsockopt(
        socket,
        SOL_SOCKET,
        SO_RCVTIMEO,
        reinterpret_cast<char const*>(&timeout),
        static_cast<int>(sizeof(timeout))
    );
#else
    timeval timeout{};
    timeout.tv_sec = 2;
    timeout.tv_usec = 0;
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
}

int sendTestBytes(TestSocket socket, char const* data, int size) {
#ifdef _WIN32
    return ::send(socket, data, size, 0);
#else
    return static_cast<int>(::send(socket, data, static_cast<std::size_t>(size), 0));
#endif
}

int receiveTestBytes(TestSocket socket, char* data, int size) {
#ifdef _WIN32
    return ::recv(socket, data, size, 0);
#else
    return static_cast<int>(::recv(socket, data, static_cast<std::size_t>(size), 0));
#endif
}

void testLoopbackAcceptReadReplyAndDisconnect() {
    TcpServer server;
    std::mutex mutex;
    std::condition_variable condition;
    std::string received;
    bool disconnected = false;
    std::atomic<bool> replyQueued{false};

    TcpServerCallbacks callbacks;
    callbacks.on_data = [&](native::net::ConnectionId id, std::span<std::uint8_t const> bytes) {
        {
            std::lock_guard lock(mutex);
            received.append(
                reinterpret_cast<char const*>(bytes.data()),
                bytes.size()
            );
        }

        bool shouldReply = false;
        {
            std::lock_guard lock(mutex);
            shouldReply = received == "ping";
        }
        if (shouldReply) {
            constexpr std::array<std::uint8_t, 4> response{
                static_cast<std::uint8_t>('p'),
                static_cast<std::uint8_t>('o'),
                static_cast<std::uint8_t>('n'),
                static_cast<std::uint8_t>('g')
            };
            replyQueued.store(server.send(id, response));
            condition.notify_all();
        }
    };
    callbacks.on_disconnect = [&](native::net::ConnectionId, DisconnectReason) {
        {
            std::lock_guard lock(mutex);
            disconnected = true;
        }
        condition.notify_all();
    };

    TcpServerConfig config;
    config.bind_address = "127.0.0.1";
    config.port = 0U;
    config.max_connections = 4U;
    config.max_queued_bytes_per_connection = 1024U;
    config.max_queued_bytes_total = 4096U;

    std::string error;
    check(server.start(config, std::move(callbacks), error), "TCP server failed to start: " + error);
    check(server.boundPort() != 0U, "OS did not assign an ephemeral listener port");

    ClientRuntime runtime;
    TestSocket client = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(client != InvalidTestSocket, "test client socket creation failed");
    setReceiveTimeout(client);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(server.boundPort());
    check(inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) == 1, "test loopback address invalid");

#ifdef _WIN32
    const int connectResult = ::connect(
        client,
        reinterpret_cast<sockaddr const*>(&address),
        static_cast<int>(sizeof(address))
    );
#else
    const int connectResult = ::connect(
        client,
        reinterpret_cast<sockaddr const*>(&address),
        sizeof(address)
    );
#endif
    check(connectResult == 0, "test client could not connect to loopback listener");

    check(sendTestBytes(client, "ping", 4) == 4, "test client could not send ping");

    std::array<char, 4> response{};
    std::size_t receivedResponse = 0U;
    while (receivedResponse < response.size()) {
        const int count = receiveTestBytes(
            client,
            response.data() + receivedResponse,
            static_cast<int>(response.size() - receivedResponse)
        );
        check(count > 0, "test client timed out waiting for pong");
        receivedResponse += static_cast<std::size_t>(count);
    }

    check(std::string(response.data(), response.size()) == "pong", "TCP reply payload did not match");
    check(replyQueued.load(), "server's bounded outbound send rejected the pong reply");

    closeTestSocket(client);

    {
        std::unique_lock lock(mutex);
        check(
            condition.wait_for(lock, std::chrono::seconds(2), [&] { return disconnected; }),
            "server did not report peer disconnect"
        );
    }

    server.stop();
    check(!server.isRunning(), "server remained active after stop");
    check(server.boundPort() == 0U, "bound port was not cleared on stop");
}

void testRejectsInvalidConnectionLimit() {
    TcpServer server;
    TcpServerConfig config;
    config.max_connections = TcpServer::MaxConnectionsSupported + 1U;

    std::string error;
    check(!server.start(config, {}, error), "server accepted an unsupported connection limit");
    check(!error.empty(), "invalid configuration did not provide an error");
}

} // namespace

int main() {
    try {
        testRejectsInvalidConnectionLimit();
        testLoopbackAcceptReadReplyAndDisconnect();
        std::cout << "Native TCP server tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native TCP server tests failed: " << error.what() << '\n';
        return 1;
    }
}
