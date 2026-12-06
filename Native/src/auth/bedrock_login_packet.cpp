#include "native/auth/bedrock_login_packet.hpp"

#include <limits>
#include <string_view>
#include <utility>

namespace native::auth {
namespace {

[[nodiscard]] bool isBase64UrlCharacter(char value) noexcept {
    return (value >= 'A' && value <= 'Z') ||
        (value >= 'a' && value <= 'z') ||
        (value >= '0' && value <= '9') ||
        value == '-' || value == '_';
}

[[nodiscard]] bool isCompactJwt(std::string const& token) noexcept {
    std::size_t separatorCount = 0U;
    std::size_t segmentLength = 0U;
    for (char character : token) {
        if (character == '.') {
            if (segmentLength == 0U) {
                return false;
            }
            ++separatorCount;
            segmentLength = 0U;
            continue;
        }
        if (!isBase64UrlCharacter(character)) {
            return false;
        }
        ++segmentLength;
    }
    return separatorCount == 2U && segmentLength != 0U;
}

void appendUnsignedVarInt(std::vector<std::uint8_t>& output, std::uint32_t value) {
    do {
        std::uint8_t next = static_cast<std::uint8_t>(value & 0x7FU);
        value >>= 7U;
        if (value != 0U) {
            next = static_cast<std::uint8_t>(next | 0x80U);
        }
        output.push_back(next);
    } while (value != 0U);
}

void appendInt32BigEndian(std::vector<std::uint8_t>& output, std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void appendAsciiString(std::vector<std::uint8_t>& output, std::string_view value) {
    const auto length = static_cast<std::uint32_t>(value.size());
    output.push_back(static_cast<std::uint8_t>(length & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((length >> 8U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((length >> 16U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((length >> 24U) & 0xFFU));
    for (char character : value) {
        output.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(character)));
    }
}

[[nodiscard]] std::string_view authenticationTypeName(
    BedrockAuthenticationType type
) noexcept {
    switch (type) {
    case BedrockAuthenticationType::full:
        return "0";
    case BedrockAuthenticationType::guest:
        return "1";
    case BedrockAuthenticationType::self_signed:
        return "2";
    }
    return {};
}

[[nodiscard]] BedrockLoginPacketResult failure(std::string message) {
    return BedrockLoginPacketResult{{}, std::move(message)};
}

} // namespace

BedrockLoginPacketResult encodeBedrockLoginPacket(
    std::uint32_t login_packet_id,
    std::uint32_t protocol_version,
    BedrockLoginMaterial const& material,
    std::int64_t now_unix_ms
) {
    const auto typeName = authenticationTypeName(material.authentication_type);
    if (typeName.empty() || material.authentication_type == BedrockAuthenticationType::guest) {
        return failure("Guest or unknown Bedrock authentication type is not supported");
    }
    if (!isCompactJwt(material.multiplayer_token)) {
        return failure("Bedrock multiplayer token is not a compact JWT");
    }
    if (!isCompactJwt(material.skin_jwt)) {
        return failure("Bedrock client skin token is not a compact JWT");
    }
    if (material.multiplayer_token_expires_at_unix_ms <= now_unix_ms) {
        return failure("Bedrock multiplayer token is expired or has no expiry");
    }

    // Mirrors ViaBedrock's current LoginPackets authInfo shape. The account
    // token is not modified or fabricated here; BDS verifies it on receipt.
    const std::string auth_info =
        R"({"AuthenticationType":)" + std::string(typeName) +
        R"(,"Certificate":"{\"chain\":[\"..\"]}\n","Token":")" +
        material.multiplayer_token + R"("})";

    constexpr std::size_t StringLengthPrefixBytes = 8U;
    constexpr auto MaxLength = std::numeric_limits<std::uint32_t>::max();
    if (auth_info.size() > static_cast<std::size_t>(MaxLength) - StringLengthPrefixBytes ||
        material.skin_jwt.size() >
            static_cast<std::size_t>(MaxLength) - StringLengthPrefixBytes - auth_info.size()) {
        return failure("Bedrock login strings exceed the supported packet size");
    }

    const auto string_bytes = static_cast<std::uint32_t>(
        auth_info.size() + material.skin_jwt.size() + StringLengthPrefixBytes
    );

    BedrockLoginPacketResult result;
    result.payload.reserve(14U + static_cast<std::size_t>(string_bytes));
    appendUnsignedVarInt(result.payload, login_packet_id);
    appendInt32BigEndian(result.payload, protocol_version);
    appendUnsignedVarInt(result.payload, string_bytes);
    appendAsciiString(result.payload, auth_info);
    appendAsciiString(result.payload, material.skin_jwt);
    return result;
}

} // namespace native::auth
