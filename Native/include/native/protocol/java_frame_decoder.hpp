#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace native::protocol {

enum class FrameDecodeStatus {
    ok,
    malformed_length,
    frame_too_large,
    already_failed,
};

// Incrementally decodes the outer Java packet frame:
// VarInt payload length followed by exactly that many payload bytes.
//
// This class deliberately does not decode packet IDs, compression, encryption,
// login state, or the semantic meaning of packets.
class JavaFrameDecoder final {
public:
    static constexpr std::size_t DefaultMaxFrameBytes = 8U * 1024U * 1024U;

    explicit JavaFrameDecoder(std::size_t maxFrameBytes = DefaultMaxFrameBytes);

    JavaFrameDecoder(JavaFrameDecoder const&) = delete;
    JavaFrameDecoder& operator=(JavaFrameDecoder const&) = delete;

    [[nodiscard]] FrameDecodeStatus feed(
        std::span<std::uint8_t const> input,
        std::vector<std::vector<std::uint8_t>>& completedFrames
    );

    // Resets all parser state. A caller should normally create a fresh decoder
    // for a new connection rather than reuse a failed decoder.
    void reset() noexcept;

    [[nodiscard]] bool failed() const noexcept { return mFailed; }
    [[nodiscard]] std::size_t maxFrameBytes() const noexcept { return mMaxFrameBytes; }
    [[nodiscard]] std::size_t bufferedMemoryBytes() const noexcept { return mPayload.capacity() + static_cast<std::size_t>(mPrefixBytes); }

private:
    [[nodiscard]] FrameDecodeStatus fail(FrameDecodeStatus status) noexcept;
    void resetCurrentFrame() noexcept;

    const std::size_t mMaxFrameBytes;
    std::uint32_t mLengthAccumulator{0};
    std::uint32_t mExpectedLength{0};
    std::uint8_t mPrefixBytes{0};
    bool mReadingPayload{false};
    bool mFailed{false};
    std::vector<std::uint8_t> mPayload;
};

} // namespace native::protocol
