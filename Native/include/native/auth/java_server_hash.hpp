#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace native::auth {

// Produces the signed hexadecimal SHA-1 digest expected by the Java Edition
// online-mode session server. Input order is server ID bytes, 16-byte shared
// secret, then the server's X.509 SubjectPublicKeyInfo DER bytes.
// This is a protocol compatibility hash, not a password hash or signature.
[[nodiscard]] std::string minecraftJavaServerHash(
    std::string_view server_id,
    std::span<std::uint8_t const> shared_secret,
    std::span<std::uint8_t const> public_key_der
);

} // namespace native::auth
