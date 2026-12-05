#include "native/protocol/java_session_manager.hpp"
#include "native/protocol/java_var_int.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using native::protocol::JavaSessionManager;
using native::protocol::JavaSessionManagerConfig;
using native::protocol::SessionFeedStatus;
using native::protocol::encodeVarInt;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testPerConnectionFragmentedFrames() {
    JavaSessionManagerConfig config;
    config.max_sessions = 2U;
    config.max_frame_bytes = 1024U;
    config.max_total_buffered_bytes = 4096U;
    config.max_input_chunk_bytes = 1024U;
    JavaSessionManager manager(config);

    check(manager.open(10U), "first connection did not open");
    check(manager.open(11U), "second connection did not open");
    check(!manager.open(12U), "manager exceeded its session limit");

    std::vector<std::vector<std::uint8_t>> frames;
    const std::vector<std::uint8_t> firstChunk{0x05U, 0x01U, 0x02U};
    check(
        manager.feed(10U, firstChunk, frames) == SessionFeedStatus::ok,
        "manager rejected a partial Java packet"
    );
    check(frames.empty(), "manager emitted a partial Java packet");

    const std::vector<std::uint8_t> otherClient{0x01U, 0x7FU};
    check(
        manager.feed(11U, otherClient, frames) == SessionFeedStatus::ok,
        "second connection did not decode independently"
    );
    check(frames.size() == 1U && frames.front() == std::vector<std::uint8_t>{0x7FU},
        "second connection's packet was incorrect");

    const std::vector<std::uint8_t> remainder{0x03U, 0x04U, 0x05U};
    check(
        manager.feed(10U, remainder, frames) == SessionFeedStatus::ok,
        "manager rejected the remaining bytes of a fragmented packet"
    );
    check(
        frames.size() == 1U &&
        frames.front() == std::vector<std::uint8_t>({0x01U, 0x02U, 0x03U, 0x04U, 0x05U}),
        "first connection's reassembled payload was incorrect"
    );

    manager.close(10U);
    manager.close(11U);
    check(manager.sessionCount() == 0U, "closed sessions were not released");
    check(manager.bufferedMemoryBytes() == 0U, "closed session buffers were retained");
}

void testAggregateMemoryCap() {
    JavaSessionManagerConfig config;
    config.max_sessions = 4U;
    config.max_frame_bytes = 1024U;
    config.max_total_buffered_bytes = 16U;
    config.max_input_chunk_bytes = 64U;
    JavaSessionManager manager(config);

    check(manager.open(20U), "connection did not open for aggregate-cap test");
    std::vector<std::vector<std::uint8_t>> frames;

    // Advertise a 40-byte frame and send only a partial body. The decoder
    // grows its allocation only as bytes arrive; manager then applies the
    // aggregate retained-buffer ceiling and drops the offending session.
    std::vector<std::uint8_t> partial{0x28U};
    partial.insert(partial.end(), 33U, 0x55U);
    check(
        manager.feed(20U, partial, frames) == SessionFeedStatus::aggregate_buffer_limit,
        "aggregate partial-frame memory cap was not enforced"
    );
    check(manager.sessionCount() == 0U, "over-budget session was not removed");
    check(manager.bufferedMemoryBytes() == 0U, "over-budget decoder memory was retained");
}

void testInputChunkAndMalformedFrameRejection() {
    JavaSessionManagerConfig config;
    config.max_sessions = 4U;
    config.max_frame_bytes = 1024U;
    config.max_total_buffered_bytes = 64U;
    config.max_input_chunk_bytes = 16U;
    JavaSessionManager manager(config);
    std::vector<std::vector<std::uint8_t>> frames;

    check(manager.open(30U), "chunk-limit connection did not open");
    const std::vector<std::uint8_t> tooMuchInput(17U, 0x01U);
    check(
        manager.feed(30U, tooMuchInput, frames) == SessionFeedStatus::input_chunk_too_large,
        "oversized input chunk was not rejected"
    );

    check(manager.open(31U), "malformed-frame connection did not open");
    const std::vector<std::uint8_t> malformed{0x80U, 0x00U};
    check(
        manager.feed(31U, malformed, frames) == SessionFeedStatus::malformed_frame,
        "non-canonical frame length was not rejected"
    );
    check(manager.sessionCount() == 0U, "failed connections were not removed");
}

void testUnknownConnection() {
    JavaSessionManager manager;
    std::vector<std::vector<std::uint8_t>> frames;
    const std::vector<std::uint8_t> input{0x01U, 0x01U};
    check(
        manager.feed(999U, input, frames) == SessionFeedStatus::unknown_connection,
        "unknown connection ID was not rejected"
    );
}

} // namespace

int main() {
    try {
        testPerConnectionFragmentedFrames();
        testAggregateMemoryCap();
        testInputChunkAndMalformedFrameRejection();
        testUnknownConnection();
        std::cout << "Native session manager tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native session manager tests failed: " << error.what() << '\n';
        return 1;
    }
}
