#include "native/protocol/java_frame_decoder.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace native::protocol {

JavaFrameDecoder::JavaFrameDecoder(std::size_t maxFrameBytes)
    : mMaxFrameBytes(maxFrameBytes) {
    if (maxFrameBytes == 0U ||
        maxFrameBytes > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
        throw std::invalid_argument("maxFrameBytes must be between 1 and INT32_MAX");
    }
}

FrameDecodeStatus JavaFrameDecoder::feed(
    std::span<std::uint8_t const> input,
    std::vector<std::vector<std::uint8_t>>& completedFrames
) {
    if (mFailed) {
        return FrameDecodeStatus::already_failed;
    }

    for (const std::uint8_t byte : input) {
        if (!mReadingPayload) {
            if (mPrefixBytes >= 5U) {
                return fail(FrameDecodeStatus::malformed_length);
            }

            // Packet lengths are non-negative signed 32-bit VarInts.
            if (mPrefixBytes == 4U && (byte & 0xF8U) != 0U) {
                return fail(FrameDecodeStatus::malformed_length);
            }

            const auto payloadBits = static_cast<std::uint32_t>(byte & 0x7FU);
            mLengthAccumulator |=
                payloadBits << static_cast<unsigned int>(mPrefixBytes * 7U);
            ++mPrefixBytes;

            if ((byte & 0x80U) != 0U) {
                if (mPrefixBytes == 5U) {
                    return fail(FrameDecodeStatus::malformed_length);
                }
                continue;
            }

            // A packet frame must contain at least a packet ID. Also reject
            // non-canonical/overlong length prefixes.
            if (mLengthAccumulator == 0U ||
                (mPrefixBytes > 1U && payloadBits == 0U)) {
                return fail(FrameDecodeStatus::malformed_length);
            }

            if (static_cast<std::size_t>(mLengthAccumulator) > mMaxFrameBytes) {
                return fail(FrameDecodeStatus::frame_too_large);
            }

            mExpectedLength = mLengthAccumulator;
            mPayload.clear();
            mPayload.reserve(static_cast<std::size_t>(mExpectedLength));
            mReadingPayload = true;
            continue;
        }

        mPayload.push_back(byte);

        if (mPayload.size() == static_cast<std::size_t>(mExpectedLength)) {
            completedFrames.push_back(std::move(mPayload));
            mPayload.clear();
            resetCurrentFrame();
        }
    }

    return FrameDecodeStatus::ok;
}

void JavaFrameDecoder::reset() noexcept {
    mFailed = false;
    mPayload.clear();
    resetCurrentFrame();
}

FrameDecodeStatus JavaFrameDecoder::fail(FrameDecodeStatus status) noexcept {
    mFailed = true;
    mPayload.clear();
    return status;
}

void JavaFrameDecoder::resetCurrentFrame() noexcept {
    mLengthAccumulator = 0U;
    mExpectedLength = 0U;
    mPrefixBytes = 0U;
    mReadingPayload = false;
}

} // namespace native::protocol
