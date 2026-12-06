#include "native/auth/java_server_hash.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace native::auth {
namespace {

constexpr std::array<std::uint32_t, 5> InitialState{
    0x67452301U, 0xEFCDAB89U, 0x98BADCFEU, 0x10325476U, 0xC3D2E1F0U
};

[[nodiscard]] constexpr std::uint32_t rotateLeft(std::uint32_t value, unsigned int bits) noexcept {
    return (value << bits) | (value >> (32U - bits));
}

class Sha1 final {
public:
    Sha1() : mState(InitialState) {}

    void update(std::span<std::uint8_t const> bytes) {
        if (bytes.size() > (std::numeric_limits<std::uint64_t>::max() - mTotalBytes)) {
            throw std::length_error("SHA-1 input length overflow");
        }
        mTotalBytes += static_cast<std::uint64_t>(bytes.size());

        std::size_t offset = 0U;
        if (mBufferedBytes != 0U) {
            const std::size_t copyCount = std::min(
                bytes.size(), mBuffer.size() - mBufferedBytes
            );
            if (copyCount != 0U) {
                std::copy_n(bytes.data(), copyCount, mBuffer.data() + mBufferedBytes);
            }
            mBufferedBytes += copyCount;
            offset += copyCount;
            if (mBufferedBytes == mBuffer.size()) {
                processBlock(mBuffer);
                mBufferedBytes = 0U;
            }
        }

        while (bytes.size() - offset >= mBuffer.size()) {
            std::array<std::uint8_t, 64> block{};
            std::copy_n(bytes.data() + offset, block.size(), block.data());
            processBlock(block);
            offset += block.size();
        }

        const std::size_t remaining = bytes.size() - offset;
        if (remaining != 0U) {
            std::copy_n(bytes.data() + offset, remaining, mBuffer.data());
            mBufferedBytes = remaining;
        }
    }

    [[nodiscard]] std::array<std::uint8_t, 20> finish() {
        // SHA-1 encodes the message length modulo 2^64, in bits.
        const std::uint64_t bitLength = mTotalBytes * 8ULL;
        mBuffer[mBufferedBytes++] = 0x80U;

        if (mBufferedBytes > 56U) {
            std::fill(mBuffer.begin() + static_cast<std::ptrdiff_t>(mBufferedBytes),
                mBuffer.end(), 0U);
            processBlock(mBuffer);
            mBufferedBytes = 0U;
        }

        std::fill(mBuffer.begin() + static_cast<std::ptrdiff_t>(mBufferedBytes),
            mBuffer.begin() + 56, 0U);
        for (unsigned int i = 0U; i < 8U; ++i) {
            mBuffer[63U - i] = static_cast<std::uint8_t>((bitLength >> (i * 8U)) & 0xFFU);
        }
        processBlock(mBuffer);

        std::array<std::uint8_t, 20> digest{};
        for (std::size_t word = 0U; word < mState.size(); ++word) {
            for (unsigned int byte = 0U; byte < 4U; ++byte) {
                digest[word * 4U + byte] = static_cast<std::uint8_t>(
                    (mState[word] >> (24U - byte * 8U)) & 0xFFU
                );
            }
        }
        return digest;
    }

private:
    void processBlock(std::array<std::uint8_t, 64> const& block) noexcept {
        std::array<std::uint32_t, 80> words{};
        for (std::size_t i = 0U; i < 16U; ++i) {
            const std::size_t offset = i * 4U;
            words[i] =
                (static_cast<std::uint32_t>(block[offset]) << 24U) |
                (static_cast<std::uint32_t>(block[offset + 1U]) << 16U) |
                (static_cast<std::uint32_t>(block[offset + 2U]) << 8U) |
                static_cast<std::uint32_t>(block[offset + 3U]);
        }
        for (std::size_t i = 16U; i < words.size(); ++i) {
            words[i] = rotateLeft(
                words[i - 3U] ^ words[i - 8U] ^ words[i - 14U] ^ words[i - 16U], 1U
            );
        }

        std::uint32_t a = mState[0U];
        std::uint32_t b = mState[1U];
        std::uint32_t c = mState[2U];
        std::uint32_t d = mState[3U];
        std::uint32_t e = mState[4U];

        for (std::size_t i = 0U; i < 80U; ++i) {
            std::uint32_t function = 0U;
            std::uint32_t constant = 0U;
            if (i < 20U) {
                function = (b & c) | ((~b) & d);
                constant = 0x5A827999U;
            } else if (i < 40U) {
                function = b ^ c ^ d;
                constant = 0x6ED9EBA1U;
            } else if (i < 60U) {
                function = (b & c) | (b & d) | (c & d);
                constant = 0x8F1BBCDCU;
            } else {
                function = b ^ c ^ d;
                constant = 0xCA62C1D6U;
            }

            const std::uint32_t temporary =
                rotateLeft(a, 5U) + function + e + constant + words[i];
            e = d;
            d = c;
            c = rotateLeft(b, 30U);
            b = a;
            a = temporary;
        }

        mState[0U] += a;
        mState[1U] += b;
        mState[2U] += c;
        mState[3U] += d;
        mState[4U] += e;
    }

    std::array<std::uint32_t, 5> mState;
    std::array<std::uint8_t, 64> mBuffer{};
    std::size_t mBufferedBytes{0U};
    std::uint64_t mTotalBytes{0U};
};

[[nodiscard]] std::string toMinecraftSignedHex(std::array<std::uint8_t, 20> digest) {
    const bool negative = (digest.front() & 0x80U) != 0U;
    if (negative) {
        for (auto& byte : digest) {
            byte = static_cast<std::uint8_t>(~byte);
        }
        for (std::size_t i = digest.size(); i > 0U; --i) {
            ++digest[i - 1U];
            if (digest[i - 1U] != 0U) {
                break;
            }
        }
    }

    constexpr char Hex[] = "0123456789abcdef";
    std::size_t firstNonZero = 0U;
    while (firstNonZero < digest.size() && digest[firstNonZero] == 0U) {
        ++firstNonZero;
    }
    if (firstNonZero == digest.size()) {
        return "0";
    }

    std::string result;
    result.reserve(negative ? 41U : 40U);
    if (negative) {
        result.push_back('-');
    }
    for (std::size_t i = firstNonZero; i < digest.size(); ++i) {
        result.push_back(Hex[(digest[i] >> 4U) & 0x0FU]);
        result.push_back(Hex[digest[i] & 0x0FU]);
    }
    const std::size_t firstDigit = negative ? 1U : 0U;
    if (result[firstDigit] == '0') {
        result.erase(firstDigit, 1U);
    }
    return result;
}

} // namespace

std::string minecraftJavaServerHash(
    std::string_view server_id,
    std::span<std::uint8_t const> shared_secret,
    std::span<std::uint8_t const> public_key_der
) {
    Sha1 sha1;
    sha1.update(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(server_id.data()), server_id.size()
    ));
    sha1.update(shared_secret);
    sha1.update(public_key_der);
    return toMinecraftSignedHex(sha1.finish());
}

} // namespace native::auth
