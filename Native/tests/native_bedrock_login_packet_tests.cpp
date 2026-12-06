#include "native/auth/bedrock_login_packet.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using native::auth::BedrockAuthenticationType;
using native::auth::BedrockLoginMaterial;
using native::auth::encodeBedrockLoginPacket;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::uint32_t readVarInt(std::vector<std::uint8_t> const& bytes, std::size_t& offset) {
    std::uint32_t value = 0U;
    unsigned int shift = 0U;
    for (unsigned int i = 0U; i < 5U; ++i) {
        check(offset < bytes.size(), "unexpected end of VarInt");
        const auto byte = bytes[offset++];
        value |= static_cast<std::uint32_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            return value;
        }
        shift += 7U;
    }
    throw std::runtime_error("overlong VarInt in encoded login packet");
}

std::uint32_t readInt32BigEndian(
    std::vector<std::uint8_t> const& bytes,
    std::size_t& offset
) {
    check(bytes.size() - offset >= 4U, "unexpected end of protocol int");
    const std::uint32_t value =
        (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
        (static_cast<std::uint32_t>(bytes[offset + 1U]) << 16U) |
        (static_cast<std::uint32_t>(bytes[offset + 2U]) << 8U) |
        static_cast<std::uint32_t>(bytes[offset + 3U]);
    offset += 4U;
    return value;
}

std::string readAsciiString(
    std::vector<std::uint8_t> const& bytes,
    std::size_t& offset
) {
    check(bytes.size() - offset >= 4U, "unexpected end of ASCII string length");
    const std::uint32_t length =
        static_cast<std::uint32_t>(bytes[offset]) |
        (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
        (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
        (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
    offset += 4U;
    check(length <= bytes.size() - offset, "ASCII string length exceeds packet");
    const auto* start = reinterpret_cast<char const*>(bytes.data() + offset);
    std::string value(start, static_cast<std::size_t>(length));
    offset += static_cast<std::size_t>(length);
    return value;
}

BedrockLoginMaterial validMaterial() {
    BedrockLoginMaterial material;
    material.authentication_type = BedrockAuthenticationType::full;
    material.multiplayer_token = "header.payload.signature";
    material.skin_jwt = "skin.payload.signature";
    material.multiplayer_token_expires_at_unix_ms = 2'000'000;
    return material;
}

void testFullAuthenticationPacketEncoding() {
    constexpr std::int64_t now = 1'000'000;
    auto result = encodeBedrockLoginPacket(1U, 777U, validMaterial(), now);
    check(static_cast<bool>(result), "valid Bedrock login material was rejected");

    std::size_t offset = 0U;
    check(readVarInt(result.payload, offset) == 1U, "wrong Login packet ID");
    check(readInt32BigEndian(result.payload, offset) == 777U, "wrong Bedrock protocol version");
    const auto bodyLength = readVarInt(result.payload, offset);
    check(bodyLength == result.payload.size() - offset,
        "Bedrock Login body length does not match encoded strings");

    const std::string authInfo = readAsciiString(result.payload, offset);
    const std::string skinJwt = readAsciiString(result.payload, offset);
    check(offset == result.payload.size(), "unexpected trailing bytes in Login packet");
    check(
        authInfo == R"({"AuthenticationType":0,"Certificate":"{\"chain\":[\"..\"]}\n","Token":"header.payload.signature"})",
        "full-auth authInfo JSON differs from the expected ViaBedrock layout"
    );
    check(skinJwt == "skin.payload.signature", "skin JWT was not preserved");
}

void testSelfSignedAuthenticationTypeIsExplicit() {
    auto material = validMaterial();
    material.authentication_type = BedrockAuthenticationType::self_signed;
    const auto result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(static_cast<bool>(result), "explicit self-signed test identity was rejected");

    std::size_t offset = 0U;
    (void)readVarInt(result.payload, offset);
    (void)readInt32BigEndian(result.payload, offset);
    (void)readVarInt(result.payload, offset);
    const std::string authInfo = readAsciiString(result.payload, offset);
    check(authInfo.find(R"("AuthenticationType":2)") != std::string::npos,
        "self-signed type was not encoded explicitly");
}

void testExpiredAndMalformedTokensAreRejected() {
    auto material = validMaterial();
    material.multiplayer_token_expires_at_unix_ms = 1'000'000;
    auto result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(!result, "expired multiplayer token was accepted");

    material = validMaterial();
    material.multiplayer_token = "not-a-jwt";
    result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(!result, "malformed multiplayer token was accepted");

    material = validMaterial();
    material.skin_jwt = "skin.payload.signature\"inject";
    result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(!result, "unsafe skin JWT was accepted");
}

void testGuestAndUnknownAuthenticationTypesAreRejected() {
    auto material = validMaterial();
    material.authentication_type = BedrockAuthenticationType::guest;
    auto result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(!result, "guest authentication was accepted without a guest identity flow");

    material = validMaterial();
    material.authentication_type = static_cast<BedrockAuthenticationType>(99U);
    result = encodeBedrockLoginPacket(1U, 777U, material, 1'000'000);
    check(!result, "unknown authentication type was accepted");
}

} // namespace

int main() {
    try {
        testFullAuthenticationPacketEncoding();
        testSelfSignedAuthenticationTypeIsExplicit();
        testExpiredAndMalformedTokensAreRejected();
        testGuestAndUnknownAuthenticationTypesAreRejected();
        std::cout << "Native Bedrock login packet tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Bedrock login packet tests failed: " << error.what() << '\n';
        return 1;
    }
}
