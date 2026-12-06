#include "native/net/tcp_server.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace native::net {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket InvalidSocket = INVALID_SOCKET;
constexpr int SocketError = SOCKET_ERROR;
#else
using Socket = int;
constexpr Socket InvalidSocket = -1;
constexpr int SocketError = -1;
#endif

constexpr std::uintptr_t InvalidListenerHandle = ~std::uintptr_t{0};
constexpr std::size_t ReadBufferBytes = 16U * 1024U;
constexpr std::size_t MaxReadBytesPerLoop = 64U * 1024U;
constexpr std::size_t MaxWriteBytesPerLoop = 256U * 1024U;

[[nodiscard]] int lastSocketError() noexcept {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

[[nodiscard]] bool isWouldBlock(int error) noexcept {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EAGAIN || error == EWOULDBLOCK;
#endif
}

void closeSocket(Socket socket) noexcept {
    if (socket == InvalidSocket) {
        return;
    }
#ifdef _WIN32
    closesocket(socket);
#else
    ::close(socket);
#endif
}

void shutdownSocket(Socket socket) noexcept {
    if (socket == InvalidSocket) {
        return;
    }
#ifdef _WIN32
    ::shutdown(socket, SD_BOTH);
#else
    ::shutdown(socket, SHUT_RDWR);
#endif
}

[[nodiscard]] bool setNonBlocking(Socket socket) noexcept {
#ifdef _WIN32
    u_long enabled = 1;
    return ioctlsocket(socket, FIONBIO, &enabled) == 0;
#else
    const int flags = fcntl(socket, F_GETFL, 0);
    return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

[[nodiscard]] bool setReuseAddress(Socket socket) noexcept {
    int enabled = 1;
#ifdef _WIN32
    return setsockopt(
        socket,
        SOL_SOCKET,
        SO_REUSEADDR,
        reinterpret_cast<char const*>(&enabled),
        static_cast<int>(sizeof(enabled))
    ) == 0;
#else
    return setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) == 0;
#endif
}

void setNoDelay(Socket socket) noexcept {
    int enabled = 1;
#ifdef _WIN32
    setsockopt(
        socket,
        IPPROTO_TCP,
        TCP_NODELAY,
        reinterpret_cast<char const*>(&enabled),
        static_cast<int>(sizeof(enabled))
    );
#else
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
#endif
}

[[nodiscard]] Socket socketFromHandle(std::uintptr_t handle) noexcept {
    return static_cast<Socket>(handle);
}

[[nodiscard]] std::uintptr_t handleFromSocket(Socket socket) noexcept {
    return static_cast<std::uintptr_t>(socket);
}

[[nodiscard]] int sendBytes(Socket socket, std::uint8_t const* data, std::size_t size) noexcept {
    const auto boundedSize = std::min(size, static_cast<std::size_t>(std::numeric_limits<int>::max()));
#ifdef _WIN32
    return ::send(socket, reinterpret_cast<char const*>(data), static_cast<int>(boundedSize), 0);
#else
#ifdef MSG_NOSIGNAL
    return static_cast<int>(::send(socket, data, boundedSize, MSG_NOSIGNAL));
#else
    return static_cast<int>(::send(socket, data, boundedSize, 0));
#endif
#endif
}

[[nodiscard]] int receiveBytes(Socket socket, std::uint8_t* data, std::size_t size) noexcept {
#ifdef _WIN32
    const auto boundedSize = std::min(size, static_cast<std::size_t>(std::numeric_limits<int>::max()));
    return ::recv(socket, reinterpret_cast<char*>(data), static_cast<int>(boundedSize), 0);
#else
    return static_cast<int>(::recv(socket, data, size, 0));
#endif
}

[[nodiscard]] std::string socketErrorText(char const* operation, int error) {
#ifdef _WIN32
    return std::string(operation) + " failed (Winsock error " + std::to_string(error) + ")";
#else
    return std::string(operation) + " failed: " + std::strerror(error);
#endif
}

struct Session {
    Socket socket{InvalidSocket};
    std::deque<std::vector<std::uint8_t>> outbound;
    std::size_t frontOffset{0};
    std::chrono::steady_clock::time_point lastActivity{std::chrono::steady_clock::now()};
};

} // namespace

TcpServer::~TcpServer() {
    stop();
}

bool TcpServer::start(
    TcpServerConfig config,
    TcpServerCallbacks callbacks,
    std::string& error
) {
    std::lock_guard lifecycleLock(mLifecycleMutex);

    if (mRunning.load()) {
        error = "TCP server is already running";
        return false;
    }

    if (mIoThread.joinable()) {
        mIoThread.join();
    }

    if (config.max_connections == 0U ||
        config.max_connections > MaxConnectionsSupported) {
        error = "max_connections must be between 1 and 48";
        return false;
    }
    if (config.max_queued_bytes_per_connection == 0U ||
        config.max_queued_bytes_total < config.max_queued_bytes_per_connection) {
        error = "outbound queue limits are invalid";
        return false;
    }
    if (config.idle_timeout.count() < 0) {
        error = "idle_timeout cannot be negative";
        return false;
    }

#ifdef _WIN32
    WSADATA data{};
    const int startupResult = WSAStartup(MAKEWORD(2, 2), &data);
    if (startupResult != 0) {
        error = socketErrorText("WSAStartup", startupResult);
        return false;
    }
    mSocketRuntimeInitialized = true;
#endif

    Socket listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == InvalidSocket) {
        error = socketErrorText("socket", lastSocketError());
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

#ifndef _WIN32
    if (listener >= FD_SETSIZE) {
        error = "listener socket exceeds the select() descriptor limit";
        closeSocket(listener);
        return false;
    }
#endif

    if (!setReuseAddress(listener) || !setNonBlocking(listener)) {
        error = socketErrorText("socket setup", lastSocketError());
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config.port);
    if (inet_pton(AF_INET, config.bind_address.c_str(), &address.sin_addr) != 1) {
        error = "bind_address must be a valid IPv4 address";
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

#ifdef _WIN32
    const int bindResult = ::bind(
        listener,
        reinterpret_cast<sockaddr const*>(&address),
        static_cast<int>(sizeof(address))
    );
#else
    const int bindResult = ::bind(listener, reinterpret_cast<sockaddr const*>(&address), sizeof(address));
#endif
    if (bindResult == SocketError) {
        error = socketErrorText("bind", lastSocketError());
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

    if (::listen(listener, SOMAXCONN) == SocketError) {
        error = socketErrorText("listen", lastSocketError());
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

    sockaddr_in boundAddress{};
#ifdef _WIN32
    int boundLength = static_cast<int>(sizeof(boundAddress));
#else
    socklen_t boundLength = static_cast<socklen_t>(sizeof(boundAddress));
#endif
    if (getsockname(listener, reinterpret_cast<sockaddr*>(&boundAddress), &boundLength) == SocketError) {
        error = socketErrorText("getsockname", lastSocketError());
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        return false;
    }

    {
        std::lock_guard outboundLock(mOutboundMutex);
        mPendingWrites.clear();
        mPendingDisconnects.clear();
        mActiveConnections.clear();
        mOutstandingByConnection.clear();
        mOutstandingWritesByConnection.clear();
        mTotalOutstandingBytes = 0U;
        mTotalOutstandingWrites = 0U;
    }

    mConfig = std::move(config);
    mCallbacks = std::move(callbacks);
    mListenerHandle = handleFromSocket(listener);
    mBoundPort.store(ntohs(boundAddress.sin_port));
    mStopRequested.store(false);
    mRunning.store(true);

    try {
        mIoThread = std::thread([this] { run(); });
    } catch (std::exception const& exception) {
        mRunning.store(false);
        mBoundPort.store(0U);
        closeSocket(listener);
        mListenerHandle = InvalidListenerHandle;
#ifdef _WIN32
        WSACleanup();
        mSocketRuntimeInitialized = false;
#endif
        error = std::string("could not start I/O thread: ") + exception.what();
        return false;
    }

    error.clear();
    return true;
}

void TcpServer::stop() noexcept {
    std::lock_guard lifecycleLock(mLifecycleMutex);

    mStopRequested.store(true);
    if (mListenerHandle != InvalidListenerHandle) {
        shutdownSocket(socketFromHandle(mListenerHandle));
    }

    if (mIoThread.joinable()) {
        mIoThread.join();
    }

    if (mListenerHandle != InvalidListenerHandle) {
        closeSocket(socketFromHandle(mListenerHandle));
        mListenerHandle = InvalidListenerHandle;
    }

#ifdef _WIN32
    if (mSocketRuntimeInitialized) {
        WSACleanup();
        mSocketRuntimeInitialized = false;
    }
#endif

    mBoundPort.store(0U);
    mRunning.store(false);
}

bool TcpServer::send(ConnectionId connection, std::span<std::uint8_t const> bytes) {
    if (!mRunning.load()) {
        return false;
    }
    if (bytes.empty()) {
        std::lock_guard outboundLock(mOutboundMutex);
        return mActiveConnections.contains(connection);
    }

    std::lock_guard outboundLock(mOutboundMutex);
    if (!mActiveConnections.contains(connection)) {
        return false;
    }

    const auto current = mOutstandingByConnection[connection];
    const auto queuedWrites = mOutstandingWritesByConnection[connection];
    if (queuedWrites >= MaxQueuedWritesPerConnection ||
        mTotalOutstandingWrites >= MaxQueuedWritesTotal) {
        return false;
    }
    if (current > mConfig.max_queued_bytes_per_connection ||
        bytes.size() > mConfig.max_queued_bytes_per_connection - current) {
        return false;
    }
    if (bytes.size() > mConfig.max_queued_bytes_total - mTotalOutstandingBytes) {
        return false;
    }

    PendingWrite pending;
    pending.connection = connection;
    pending.bytes.assign(bytes.begin(), bytes.end());
    mPendingWrites.push_back(std::move(pending));

    mOutstandingByConnection[connection] = current + bytes.size();
    mOutstandingWritesByConnection[connection] = queuedWrites + 1U;
    mTotalOutstandingBytes += bytes.size();
    ++mTotalOutstandingWrites;
    return true;
}

bool TcpServer::disconnect(ConnectionId connection, DisconnectReason reason) {
    if (!mRunning.load()) {
        return false;
    }
    std::lock_guard outboundLock(mOutboundMutex);
    if (!mActiveConnections.contains(connection)) {
        return false;
    }
    mPendingDisconnects.try_emplace(connection, reason);
    return true;
}

void TcpServer::unregisterConnection(ConnectionId connection) noexcept {
    std::lock_guard outboundLock(mOutboundMutex);
    const auto found = mOutstandingByConnection.find(connection);
    if (found != mOutstandingByConnection.end()) {
        mTotalOutstandingBytes -= found->second;
        mOutstandingByConnection.erase(found);
    }
    const auto writeCount = mOutstandingWritesByConnection.find(connection);
    if (writeCount != mOutstandingWritesByConnection.end()) {
        mTotalOutstandingWrites -= writeCount->second;
        mOutstandingWritesByConnection.erase(writeCount);
    }
    mActiveConnections.erase(connection);
}

void TcpServer::accountSent(ConnectionId connection, std::size_t bytes) noexcept {
    std::lock_guard outboundLock(mOutboundMutex);
    const auto found = mOutstandingByConnection.find(connection);
    if (found == mOutstandingByConnection.end()) {
        return;
    }

    const std::size_t accounted = std::min(bytes, found->second);
    found->second -= accounted;
    mTotalOutstandingBytes -= accounted;
}

void TcpServer::accountWriteCompleted(ConnectionId connection) noexcept {
    std::lock_guard outboundLock(mOutboundMutex);
    const auto found = mOutstandingWritesByConnection.find(connection);
    if (found == mOutstandingWritesByConnection.end()) {
        return;
    }
    if (found->second > 0U) {
        --found->second;
        --mTotalOutstandingWrites;
    }
}

void TcpServer::run() noexcept {
    std::unordered_map<ConnectionId, Session> sessions;
    ConnectionId nextConnectionId = 1U;
    Socket listener = socketFromHandle(mListenerHandle);

    const auto disconnect = [this, &sessions](ConnectionId id, DisconnectReason reason) {
        const auto found = sessions.find(id);
        if (found == sessions.end()) {
            return;
        }

        shutdownSocket(found->second.socket);
        closeSocket(found->second.socket);
        sessions.erase(found);
        unregisterConnection(id);

        if (mCallbacks.on_disconnect) {
            try {
                mCallbacks.on_disconnect(id, reason);
            } catch (...) {
                // Exceptions must not escape the I/O thread.
            }
        }
    };

    try {
        std::array<std::uint8_t, ReadBufferBytes> readBuffer{};

        while (!mStopRequested.load()) {
            std::deque<PendingWrite> pendingWrites;
            std::unordered_map<ConnectionId, DisconnectReason> pendingDisconnects;
            {
                std::lock_guard outboundLock(mOutboundMutex);
                pendingWrites.swap(mPendingWrites);
                pendingDisconnects.swap(mPendingDisconnects);
            }

            for (auto const& [id, reason] : pendingDisconnects) {
                disconnect(id, reason);
            }

            for (auto& pending : pendingWrites) {
                const auto found = sessions.find(pending.connection);
                if (found == sessions.end()) {
                    continue;
                }

                if (mCallbacks.on_prepare_write) {
                    std::vector<std::uint8_t> prepared;
                    bool accepted = false;
                    try {
                        accepted = mCallbacks.on_prepare_write(
                            pending.connection,
                            pending.bytes,
                            prepared
                        );
                    } catch (...) {
                        accepted = false;
                    }
                    if (!accepted || prepared.empty()) {
                        disconnect(pending.connection, DisconnectReason::callback_error);
                        continue;
                    }
                    found->second.outbound.push_back(std::move(prepared));
                } else {
                    found->second.outbound.push_back(std::move(pending.bytes));
                }
            }

            fd_set readSet;
            fd_set writeSet;
            FD_ZERO(&readSet);
            FD_ZERO(&writeSet);
            FD_SET(listener, &readSet);

#ifndef _WIN32
            int maxSocket = listener;
#endif
            for (auto const& [id, session] : sessions) {
                (void)id;
                FD_SET(session.socket, &readSet);
                if (!session.outbound.empty()) {
                    FD_SET(session.socket, &writeSet);
                }
#ifndef _WIN32
                maxSocket = std::max(maxSocket, session.socket);
#endif
            }

            timeval timeout{};
            timeout.tv_sec = 0;
            timeout.tv_usec = 20000;

#ifdef _WIN32
            const int ready = select(0, &readSet, &writeSet, nullptr, &timeout);
#else
            const int ready = select(maxSocket + 1, &readSet, &writeSet, nullptr, &timeout);
#endif
            if (ready == SocketError) {
                if (mStopRequested.load()) {
                    break;
                }
                throw std::runtime_error(socketErrorText("select", lastSocketError()));
            }

            if (FD_ISSET(listener, &readSet)) {
                while (!mStopRequested.load() && sessions.size() < mConfig.max_connections) {
                    sockaddr_in remoteAddress{};
#ifdef _WIN32
                    int remoteLength = static_cast<int>(sizeof(remoteAddress));
#else
                    socklen_t remoteLength = static_cast<socklen_t>(sizeof(remoteAddress));
#endif
                    Socket client = ::accept(
                        listener,
                        reinterpret_cast<sockaddr*>(&remoteAddress),
                        &remoteLength
                    );
                    if (client == InvalidSocket) {
                        const int error = lastSocketError();
                        if (isWouldBlock(error)) {
                            break;
                        }
                        if (mStopRequested.load()) {
                            break;
                        }
                        break;
                    }

#ifndef _WIN32
                    if (client >= FD_SETSIZE) {
                        closeSocket(client);
                        continue;
                    }
#endif
                    if (!setNonBlocking(client)) {
                        closeSocket(client);
                        continue;
                    }
                    setNoDelay(client);

                    const ConnectionId id = nextConnectionId++;
                    Session session;
                    session.socket = client;
                    sessions.emplace(id, std::move(session));
                    {
                        std::lock_guard outboundLock(mOutboundMutex);
                        mActiveConnections.insert(id);
                        mOutstandingByConnection.emplace(id, 0U);
                    }

                    if (mCallbacks.on_connect) {
                        try {
                            mCallbacks.on_connect(id);
                        } catch (...) {
                            disconnect(id, DisconnectReason::callback_error);
                        }
                    }
                }
            }

            std::vector<std::pair<ConnectionId, DisconnectReason>> toDisconnect;
            toDisconnect.reserve(sessions.size());

            for (auto& [id, session] : sessions) {
                if (FD_ISSET(session.socket, &readSet)) {
                    bool keepReading = true;
                    std::size_t readThisLoop = 0U;
                    while (keepReading && readThisLoop < MaxReadBytesPerLoop) {
                        const std::size_t readAllowance = std::min(
                            readBuffer.size(),
                            MaxReadBytesPerLoop - readThisLoop
                        );
                        const int received = receiveBytes(
                            session.socket,
                            readBuffer.data(),
                            readAllowance
                        );
                        if (received > 0) {
                            const auto count = static_cast<std::size_t>(received);
                            readThisLoop += count;
                            session.lastActivity = std::chrono::steady_clock::now();
                            if (mCallbacks.on_data) {
                                try {
                                    mCallbacks.on_data(
                                        id,
                                        std::span<std::uint8_t const>(readBuffer.data(), count)
                                    );
                                } catch (...) {
                                    toDisconnect.emplace_back(id, DisconnectReason::callback_error);
                                    keepReading = false;
                                }
                            }
                            continue;
                        }
                        if (received == 0) {
                            toDisconnect.emplace_back(id, DisconnectReason::peer_closed);
                            keepReading = false;
                            continue;
                        }

                        const int error = lastSocketError();
                        if (!isWouldBlock(error)) {
                            toDisconnect.emplace_back(id, DisconnectReason::io_error);
                        }
                        keepReading = false;
                    }
                }

                if (!session.outbound.empty() && FD_ISSET(session.socket, &writeSet)) {
                    std::size_t writtenThisLoop = 0U;
                    while (!session.outbound.empty() && writtenThisLoop < MaxWriteBytesPerLoop) {
                        auto& front = session.outbound.front();
                        const std::size_t remaining = front.size() - session.frontOffset;
                        const int sent = sendBytes(
                            session.socket,
                            front.data() + session.frontOffset,
                            remaining
                        );
                        if (sent > 0) {
                            const auto count = static_cast<std::size_t>(sent);
                            session.frontOffset += count;
                            writtenThisLoop += count;
                            session.lastActivity = std::chrono::steady_clock::now();
                            accountSent(id, count);
                            if (session.frontOffset == front.size()) {
                                session.outbound.pop_front();
                                session.frontOffset = 0U;
                                accountWriteCompleted(id);
                            }
                            continue;
                        }
                        if (sent == 0) {
                            toDisconnect.emplace_back(id, DisconnectReason::peer_closed);
                            break;
                        }

                        const int error = lastSocketError();
                        if (!isWouldBlock(error)) {
                            toDisconnect.emplace_back(id, DisconnectReason::io_error);
                        }
                        break;
                    }
                }

                if (mConfig.idle_timeout.count() > 0 &&
                    std::chrono::steady_clock::now() - session.lastActivity > mConfig.idle_timeout) {
                    toDisconnect.emplace_back(id, DisconnectReason::idle_timeout);
                }
            }

            for (auto const& [id, reason] : toDisconnect) {
                disconnect(id, reason);
            }
        }
    } catch (...) {
        // A transport-level failure closes every accepted connection safely.
    }

    std::vector<ConnectionId> remaining;
    remaining.reserve(sessions.size());
    for (auto const& [id, session] : sessions) {
        (void)session;
        remaining.push_back(id);
    }
    for (const ConnectionId id : remaining) {
        disconnect(id, mStopRequested.load()
            ? DisconnectReason::server_stopping
            : DisconnectReason::io_error);
    }

    {
        std::lock_guard outboundLock(mOutboundMutex);
        mPendingWrites.clear();
        mPendingDisconnects.clear();
        mActiveConnections.clear();
        mOutstandingByConnection.clear();
        mOutstandingWritesByConnection.clear();
        mTotalOutstandingBytes = 0U;
        mTotalOutstandingWrites = 0U;
    }

    mRunning.store(false);
}

} // namespace native::net
