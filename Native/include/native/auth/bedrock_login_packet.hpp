#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace native::auth {

enum class BedrockAuthenticationType : std::uint8_t {
    full = 0,
    guest = 1,
    self_signed = 2,
};

// This material is produced by an authenticated account provider (for example,
// an import of ViaProxy's BedrockAuthManager state). The packet builder only
// checks structure/expiry. It does not claim to cryptographically verify JWTs;
// BDS remains responsible for validating the incoming Bedrock login.
struct BedrockLoginMaterial {
    BedrockAuthenticationType authentication_type{BedrockAuthenticationType::full};
    std::string multiplayer_token;
    std::string skin_jwt;
    std::int64_t multiplayer_token_expires_at_unix_ms{0};
};

struct BedrockLoginPacketResult {
    std::vector<std::uint8_t> payload;
    std::string error;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error.empty() && !payload.empty();
    }
};

// Encodes the Bedrock Login packet payload in the same field order used by
// ViaBedrock: packet ID (unsigned VarInt), protocol version (big-endian int),
// total string bytes (unsigned VarInt), then two little-endian length-prefixed
// ASCII strings: authInfo JSON and client skin JWT.
//
// login_packet_id is supplied by the version-specific Bedrock packet registry.
// now_unix_ms is injectable so expiry handling can be tested deterministically.
[[nodiscard]] BedrockLoginPacketResult encodeBedrockLoginPacket(
    std::uint32_t login_packet_id,
    std::uint32_t protocol_version,
    BedrockLoginMaterial const& material,
    std::int64_t now_unix_ms
);

} // namespace native::auth
