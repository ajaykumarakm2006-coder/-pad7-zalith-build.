#include "native/protocol/java_frame_decoder.hpp"
#include "native/protocol/java_var_int.hpp"

#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using native::protocol::FrameDecodeStatus;
using native::protocol::JavaFrameDecoder;
using native::protocol::VarIntStatus;
using native::protocol::decodeVarInt;
using native::protocol::encodeVarInt;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void appendFrame(
    std::vector<std::uint8_t>& wire,
    std::initializer_list<std::uint8_t> payload
) {
    const auto prefix = encodeVarInt(static_cast<std::int32_t>(payload.size()));
    wire.insert(wire.end(), prefix.begin(), prefix.end());
    wire.insert(wire.end(), payload.begin(), payload.end());
}

void testVarIntRoundTrips() {
    const std::vector<std::int32_t> values{
        0,
        1,
        2,
        127,
        128,
        255,
        25565,
        std::numeric_limits<std::int32_t>::max(),
        -1,
        std::numeric_limits<std::int32_t>::min(),
    };

    for (const std::int32_t value : values) {
        const auto encoded = encodeVarInt(value);
        const auto decoded = decodeVarInt(encoded);

        check(decoded.status == VarIntStatus::complete, "VarInt round-trip did not complete");
        check(decoded.value == value, "VarInt round-trip changed the value");
        check(decoded.bytes_consumed == encoded.size(), "VarInt consumed the wrong byte count");
    }
}

void testVarIntIncompleteAndMalformed() {
    const std::vector<std::uint8_t> incomplete{0x80U};
    check(
        decodeVarInt(incomplete).status == VarIntStatus::incomplete,
        "A partial VarInt should request more bytes"
    );

    const std::vector<std::uint8_t> overlong{0x80U, 0x00U};
    check(
        decodeVarInt(overlong).status == VarIntStatus::malformed,
        "An overlong VarInt should be rejected"
    );

    const std::vector<std::uint8_t> tooLong{
        0x80U, 0x80U, 0x80U, 0x80U, 0x80U
    };
    check(
        decodeVarInt(tooLong).status == VarIntStatus::malformed,
        "A VarInt with an invalid fifth byte should be rejected"
    );
}

void testFrameDecoderFragmentedPrefixAndPayload() {
    JavaFrameDecoder decoder;
    std::vector<std::uint8_t> wire;
    std::vector<std::uint8_t> payload(130U, 0x5AU);
    const auto prefix = encodeVarInt(static_cast<std::int32_t>(payload.size()));
    wire.insert(wire.end(), prefix.begin(), prefix.end());
    wire.insert(wire.end(), payload.begin(), payload.end());

    std::vector<std::vector<std::uint8_t>> frames;
    check(
        decoder.feed(std::span<std::uint8_t const>(wire.data(), 1U), frames) == FrameDecodeStatus::ok,
        "Decoder rejected a fragmented length prefix"
    );
    check(frames.empty(), "Decoder emitted a frame before receiving its payload");

    check(
        decoder.feed(
            std::span<std::uint8_t const>(wire.data() + 1U, 17U),
            frames
        ) == FrameDecodeStatus::ok,
        "Decoder rejected a fragmented frame body"
    );
    check(frames.empty(), "Decoder emitted a partial frame");

    check(
        decoder.feed(
            std::span<std::uint8_t const>(wire.data() + 18U, wire.size() - 18U),
            frames
        ) == FrameDecodeStatus::ok,
        "Decoder rejected the remaining frame body"
    );
    check(frames.size() == 1U, "Decoder did not emit exactly one complete frame");
    check(frames.front() == payload, "Decoder changed the frame payload");
}

void testFrameDecoderMultipleFrames() {
    JavaFrameDecoder decoder;
    std::vector<std::uint8_t> wire;
    appendFrame(wire, {0x01U, 0x02U, 0x03U});
    appendFrame(wire, {0x7FU});
    appendFrame(wire, {0x00U, 0xFFU});

    std::vector<std::vector<std::uint8_t>> frames;
    check(decoder.feed(wire, frames) == FrameDecodeStatus::ok, "Decoder rejected concatenated frames");
    check(frames.size() == 3U, "Decoder did not split concatenated frames");
    check(frames[0] == std::vector<std::uint8_t>({0x01U, 0x02U, 0x03U}), "Frame 1 mismatch");
    check(frames[1] == std::vector<std::uint8_t>({0x7FU}), "Frame 2 mismatch");
    check(frames[2] == std::vector<std::uint8_t>({0x00U, 0xFFU}), "Frame 3 mismatch");
}

void testFrameDecoderRejectsInvalidAndOversizedFrames() {
    {
        JavaFrameDecoder decoder;
        std::vector<std::vector<std::uint8_t>> frames;
        const std::vector<std::uint8_t> emptyFrame{0x00U};
        check(
            decoder.feed(emptyFrame, frames) == FrameDecodeStatus::malformed_length,
            "Empty packet frames must be rejected"
        );
        check(decoder.failed(), "Decoder must enter failed state after malformed input");
        check(
            decoder.feed({}, frames) == FrameDecodeStatus::already_failed,
            "Failed decoder must refuse further input"
        );
    }

    {
        JavaFrameDecoder decoder;
        std::vector<std::vector<std::uint8_t>> frames;
        const std::vector<std::uint8_t> overlongLength{0x81U, 0x00U};
        check(
            decoder.feed(overlongLength, frames) == FrameDecodeStatus::malformed_length,
            "Overlong frame lengths must be rejected"
        );
    }

    {
        JavaFrameDecoder decoder(3U);
        std::vector<std::vector<std::uint8_t>> frames;
        const std::vector<std::uint8_t> oversizedLength{0x04U};
        check(
            decoder.feed(oversizedLength, frames) == FrameDecodeStatus::frame_too_large,
            "Frames above the configured size limit must be rejected"
        );
    }
}

} // namespace

int main() {
    try {
        testVarIntRoundTrips();
        testVarIntIncompleteAndMalformed();
        testFrameDecoderFragmentedPrefixAndPayload();
        testFrameDecoderMultipleFrames();
        testFrameDecoderRejectsInvalidAndOversizedFrames();
        std::cout << "Native protocol tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native protocol tests failed: " << error.what() << '\n';
        return 1;
    }
}
