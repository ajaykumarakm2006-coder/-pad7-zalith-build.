#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace native::net {

using ConnectionId = std::uint64_t;

enum class DisconnectReason {
    peer_closed,
    io_error,
    idle_timeout,
    server_stopping,
    callback_error,
    protocol_error,
};

struct TcpServerConfig {
    // IPv4 address only. The default is deliberately loopback-only.
    std::string bind_address{"127.0.0.1"};
    std::uint16_t port{0}; // 0 asks the OS to choose an available port.
    std::size_t max_connections{32};
    std::size_t max_queued_bytes_per_connection{256U * 1024U};
    std::size_t max_queued_bytes_total{4U * 1024U * 1024U};
    std::chrono::milliseconds idle_timeout{std::chrono::seconds(30)};
};

struct TcpServerCallbacks {
    std::function<void(ConnectionId)> on_connect;
    // The span is valid only for the duration of this callback. Copy bytes if
    // they need to be retained. Callbacks run on the one I/O thread and should
    // not block or call stop().
    std::function<void(ConnectionId, std::span<std::uint8_t const>)> on_data;
    // Runs on the I/O thread immediately before queued bytes are appended to
    // the socket write queue. It may apply a continuous stream transform such
    // as AES/CFB8. Return false to close the connection.
    std::function<bool(ConnectionId, std::span<std::uint8_t const>, std::vector<std::uint8_t>&)> on_prepare_write;
    std::function<void(ConnectionId, DisconnectReason)> on_disconnect;
};

// One I/O thread owns all accepted sockets. Other threads may queue bounded
// outbound data through send(). This avoids one thread and an unbounded queue
// per player. The class is a transport layer only: it does not parse Minecraft
// packets or authenticate users.
class TcpServer final {
public:
    static constexpr std::size_t MaxConnectionsSupported = 48U;
    static constexpr std::size_t MaxQueuedWritesPerConnection = 256U;
    static constexpr std::size_t MaxQueuedWritesTotal = 4096U;

    TcpServer() = default;
    ~TcpServer();

    TcpServer(TcpServer const&) = delete;
    TcpServer& operator=(TcpServer const&) = delete;

    [[nodiscard]] bool start(
        TcpServerConfig config,
        TcpServerCallbacks callbacks,
        std::string& error
    );

    void stop() noexcept;

    // Copies bytes into a bounded queue. Returns false for unknown/closed
    // sessions or when either per-connection or global limits would be crossed.
    [[nodiscard]] bool send(ConnectionId connection, std::span<std::uint8_t const> bytes);
    [[nodiscard]] bool disconnect(ConnectionId connection, DisconnectReason reason);

    [[nodiscard]] bool isRunning() const noexcept { return mRunning.load(); }
    [[nodiscard]] std::uint16_t boundPort() const noexcept { return mBoundPort.load(); }

private:
    struct PendingWrite {
        ConnectionId connection{0};
        std::vector<std::uint8_t> bytes;
    };

    void run() noexcept;
    void unregisterConnection(ConnectionId connection) noexcept;
    void accountSent(ConnectionId connection, std::size_t bytes) noexcept;
    void accountWriteCompleted(ConnectionId connection) noexcept;

    mutable std::mutex mLifecycleMutex;
    std::mutex mOutboundMutex;
    std::deque<PendingWrite> mPendingWrites;
    std::unordered_map<ConnectionId, DisconnectReason> mPendingDisconnects;
    std::unordered_set<ConnectionId> mActiveConnections;
    std::unordered_map<ConnectionId, std::size_t> mOutstandingByConnection;
    std::unordered_map<ConnectionId, std::size_t> mOutstandingWritesByConnection;
    std::size_t mTotalOutstandingBytes{0};
    std::size_t mTotalOutstandingWrites{0};

    TcpServerConfig mConfig;
    TcpServerCallbacks mCallbacks;
    std::uintptr_t mListenerHandle{~std::uintptr_t{0}};
    std::thread mIoThread;
    std::atomic<bool> mStopRequested{false};
    std::atomic<bool> mRunning{false};
    std::atomic<std::uint16_t> mBoundPort{0};
    bool mSocketRuntimeInitialized{false};
};

} // namespace native::net
