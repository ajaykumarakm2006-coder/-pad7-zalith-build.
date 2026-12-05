#include "native/protocol/java_session_manager.hpp"

#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace native::protocol {

JavaSessionManager::JavaSessionManager(JavaSessionManagerConfig config)
    : mConfig(config) {
    if (config.max_sessions == 0U ||
        config.max_frame_bytes == 0U ||
        config.max_total_buffered_bytes == 0U ||
        config.max_input_chunk_bytes == 0U) {
        throw std::invalid_argument("Java session manager limits must be non-zero");
    }
    if (config.max_total_buffered_bytes == std::numeric_limits<std::size_t>::max()) {
        throw std::invalid_argument("total buffered-memory limit is too large");
    }
}

bool JavaSessionManager::open(JavaConnectionId connection) {
    if (mSessions.contains(connection) || mSessions.size() >= mConfig.max_sessions) {
        return false;
    }

    mSessions.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(connection),
        std::forward_as_tuple(mConfig.max_frame_bytes)
    );
    return true;
}

void JavaSessionManager::close(JavaConnectionId connection) noexcept {
    mSessions.erase(connection);
}

void JavaSessionManager::clear() noexcept {
    mSessions.clear();
}

SessionFeedStatus JavaSessionManager::feed(
    JavaConnectionId connection,
    std::span<std::uint8_t const> input,
    std::vector<std::vector<std::uint8_t>>& completedFrames
) {
    completedFrames.clear();

    const auto found = mSessions.find(connection);
    if (found == mSessions.end()) {
        return SessionFeedStatus::unknown_connection;
    }

    if (input.size() > mConfig.max_input_chunk_bytes) {
        mSessions.erase(found);
        return SessionFeedStatus::input_chunk_too_large;
    }

    const FrameDecodeStatus decodeStatus = found->second.feed(input, completedFrames);
    switch (decodeStatus) {
    case FrameDecodeStatus::ok:
        break;
    case FrameDecodeStatus::malformed_length:
        completedFrames.clear();
        mSessions.erase(found);
        return SessionFeedStatus::malformed_frame;
    case FrameDecodeStatus::frame_too_large:
        completedFrames.clear();
        mSessions.erase(found);
        return SessionFeedStatus::frame_too_large;
    case FrameDecodeStatus::already_failed:
        completedFrames.clear();
        mSessions.erase(found);
        return SessionFeedStatus::already_failed;
    }

    if (calculateBufferedMemoryBytes() > mConfig.max_total_buffered_bytes) {
        completedFrames.clear();
        mSessions.erase(connection);
        return SessionFeedStatus::aggregate_buffer_limit;
    }

    return SessionFeedStatus::ok;
}

std::size_t JavaSessionManager::bufferedMemoryBytes() const noexcept {
    return calculateBufferedMemoryBytes();
}

std::size_t JavaSessionManager::calculateBufferedMemoryBytes() const noexcept {
    std::size_t total = 0U;
    for (auto const& [connection, decoder] : mSessions) {
        (void)connection;
        const std::size_t current = decoder.bufferedMemoryBytes();
        if (current > mConfig.max_total_buffered_bytes - total) {
            return mConfig.max_total_buffered_bytes + 1U;
        }
        total += current;
    }
    return total;
}

} // namespace native::protocol
