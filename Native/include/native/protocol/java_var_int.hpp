#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace native::protocol {

enum class VarIntStatus {
    complete,
    incomplete,
    malformed,
};

struct VarIntResult {
    VarIntStatus status{VarIntStatus::incomplete};
    std::int32_t value{0};
    std::size_t bytes_consumed{0};
};

// Decodes the signed 32-bit VarInt used by the Java protocol.
// Overlong encodings and values longer than five bytes are rejected.
[[nodiscard]] VarIntResult decodeVarInt(std::span<std::uint8_t const> input) noexcept;

// Encodes a signed 32-bit Java protocol VarInt.
[[nodiscard]] std::vector<std::uint8_t> encodeVarInt(std::int32_t value);

} // namespace native::protocol
