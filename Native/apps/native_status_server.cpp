#include "native/net/java_tcp_gateway.hpp"

#include <charconv>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>

namespace {
volatile std::sig_atomic_t gRunning = 1;

void handleSignal(int) {
    gRunning = 0;
}

bool parsePort(char const* text, std::uint16_t& port) {
    unsigned int value = 0U;
    const std::string input{text};
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size() ||
        value == 0U || value > 65535U) {
        return false;
    }
    port = static_cast<std::uint16_t>(value);
    return true;
}
} // namespace

int main(int argc, char** argv) {
    std::string bindAddress = "0.0.0.0";
    std::uint16_t port = 25580U;

    if (argc > 1) {
        bindAddress = argv[1];
    }
    if (argc > 2 && !parsePort(argv[2], port)) {
        std::cerr << "Invalid TCP port. Usage: native_status_server [bind-ipv4] [port]\n";
        return 2;
    }
    if (argc > 3) {
        std::cerr << "Usage: native_status_server [bind-ipv4] [port]\n";
        return 2;
    }

    native::net::JavaTcpGatewayConfig config;
    config.tcp.bind_address = bindAddress;
    config.tcp.port = port;
    config.tcp.max_connections = 8U;
    config.tcp.max_queued_bytes_per_connection = 64U * 1024U;
    config.tcp.max_queued_bytes_total = 512U * 1024U;
    config.tcp.idle_timeout = std::chrono::seconds(15);
    config.sessions.max_sessions = 8U;
    config.sessions.max_frame_bytes = 64U * 1024U;
    config.sessions.max_total_buffered_bytes = 512U * 1024U;
    config.sessions.max_input_chunk_bytes = 16U * 1024U;
    config.status_json =
        R"({"version":{"name":"1.21.11 (Native status-only)","protocol":774},)"
        R"("players":{"max":8,"online":0,"sample":[]},)"
        R"("description":{"text":"Native C++ test endpoint - status ping only; login/gameplay disabled"}})";

    native::net::JavaTcpGateway gateway;
    std::string error;
    if (!gateway.start(std::move(config), {}, error)) {
        std::cerr << "Could not start Native status listener: " << error << '\n';
        return 1;
    }

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);
    std::cout << "Native status-only listener active on "
              << bindAddress << ':' << gateway.boundPort()
              << " (Java 1.21.11 status protocol 774; login disabled)\n"
              << std::flush;

    while (gRunning != 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    gateway.stop();
    std::cout << "Native status listener stopped\n";
    return 0;
}
