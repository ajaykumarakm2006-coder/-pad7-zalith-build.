#include "native/protocol/java_var_int.hpp"

#include <bit>

namespace native::protocol {

VarIntResult decodeVarInt(std::span<std::uint8_t const> input) noexcept {
    std::uint32_t bits = 0;

    for (std::size_t index = 0; index < 5; ++index) {
        if (index >= input.size()) {
            return {VarIntStatus::incomplete, 0, 0};
        }

        const std::uint8_t byte = input[index];

        // A 32-bit VarInt has only four payload bits in its fifth byte.
        // The continuation bit is not permitted after byte five.
        if (index == 4 && (byte & 0xF0U) != 0U) {
            return {VarIntStatus::malformed, 0, 0};
        }

        const auto payload = static_cast<std::uint32_t>(byte & 0x7FU);
        bits |= payload << static_cast<unsigned int>(index * 7U);

        if ((byte & 0x80U) == 0U) {
            // Reject a redundant final zero group (for example 0x80 0x00).
            if (index > 0 && payload == 0U) {
                return {VarIntStatus::malformed, 0, 0};
            }

            return {
                VarIntStatus::complete,
                std::bit_cast<std::int32_t>(bits),
                index + 1U
            };
        }
    }

    return {VarIntStatus::malformed, 0, 0};
}

std::vector<std::uint8_t> encodeVarInt(std::int32_t value) {
    std::uint32_t remaining = std::bit_cast<std::uint32_t>(value);
    std::vector<std::uint8_t> encoded;
    encoded.reserve(5);

    do {
        std::uint8_t byte = static_cast<std::uint8_t>(remaining & 0x7FU);
        remaining >>= 7U;

        if (remaining != 0U) {
            byte = static_cast<std::uint8_t>(byte | 0x80U);
        }

        encoded.push_back(byte);
    } while (remaining != 0U);

    return encoded;
}

} // namespace native::protocol
