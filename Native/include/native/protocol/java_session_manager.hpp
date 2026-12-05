#pragma once

#include "native/protocol/java_frame_decoder.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace native::protocol {

using JavaConnectionId = std::uint64_t;

struct JavaSessionManagerConfig {
    std::size_t max_sessions{48U};
    std::size_t max_frame_bytes{2U * 1024U * 1024U};
    std::size_t max_total_buffered_bytes{8U * 1024U * 1024U};
    std::size_t max_input_chunk_bytes{64U * 1024U};
};

enum class SessionFeedStatus {
    ok,
    unknown_connection,
    input_chunk_too_large,
    malformed_frame,
    frame_too_large,
    aggregate_buffer_limit,
    already_failed,
};

// Owns one incremental Java frame decoder per TCP connection. This class is
// intentionally single-thread-owned: use it from TcpServer's I/O callback
// thread. It bounds both individual packet sizes and total incomplete-frame
// memory across every live Java connection.
class JavaSessionManager final {
public:
    explicit JavaSessionManager(JavaSessionManagerConfig config = {});

    JavaSessionManager(JavaSessionManager const&) = delete;
    JavaSessionManager& operator=(JavaSessionManager const&) = delete;

    [[nodiscard]] bool open(JavaConnectionId connection);
    void close(JavaConnectionId connection) noexcept;
    void clear() noexcept;

    // completedFrames is cleared before use. On any failure the offending
    // session is removed, so callers should close that TCP connection.
    [[nodiscard]] SessionFeedStatus feed(
        JavaConnectionId connection,
        std::span<std::uint8_t const> input,
        std::vector<std::vector<std::uint8_t>>& completedFrames
    );

    [[nodiscard]] std::size_t sessionCount() const noexcept { return mSessions.size(); }
    [[nodiscard]] std::size_t bufferedMemoryBytes() const noexcept;

private:
    [[nodiscard]] std::size_t calculateBufferedMemoryBytes() const noexcept;

    JavaSessionManagerConfig mConfig;
    std::unordered_map<JavaConnectionId, JavaFrameDecoder> mSessions;
};

} // namespace native::protocol
