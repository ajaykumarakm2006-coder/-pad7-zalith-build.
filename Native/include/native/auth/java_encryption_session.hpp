#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace native::auth {

// One RSA/AES session per Java TCP connection. The public key is sent in the
// Login Encryption Request; the client returns the RSA-encrypted 16-byte
// shared secret and encrypted verify token. Once accepted, AES/CFB8 contexts
// remain active across packet boundaries in each direction.
class JavaEncryptionSession final {
public:
    [[nodiscard]] static std::unique_ptr<JavaEncryptionSession> create(
        std::string server_id,
        std::string& error
    );

    ~JavaEncryptionSession();

    JavaEncryptionSession(JavaEncryptionSession const&) = delete;
    JavaEncryptionSession& operator=(JavaEncryptionSession const&) = delete;

    // Creates the unencrypted clientbound Login Encryption Request packet
    // payload (packet ID 0x01). Vanilla servers use an empty server ID.
    [[nodiscard]] std::vector<std::uint8_t> buildEncryptionRequestPacket() const;

    [[nodiscard]] std::span<std::uint8_t const> publicKeyDer() const noexcept;
    [[nodiscard]] std::span<std::uint8_t const> verifyToken() const noexcept;

    // Decrypts and validates the serverbound Encryption Response fields.
    // On success, initializes both continuous AES/CFB8 stream contexts and
    // returns the Minecraft signed-hex server hash for hasJoined verification.
    [[nodiscard]] bool acceptEncryptionResponse(
        std::span<std::uint8_t const> encrypted_shared_secret,
        std::span<std::uint8_t const> encrypted_verify_token,
        std::string& server_hash,
        std::string& error
    );

    // These functions advance their respective stream cipher state. Call them
    // once per byte stream chunk, in transport order; do not reset per packet.
    [[nodiscard]] bool encrypt(
        std::span<std::uint8_t const> plaintext,
        std::vector<std::uint8_t>& ciphertext,
        std::string& error
    );

    [[nodiscard]] bool decrypt(
        std::span<std::uint8_t const> ciphertext,
        std::vector<std::uint8_t>& plaintext,
        std::string& error
    );

    [[nodiscard]] bool isEnabled() const noexcept;

private:
    struct Impl;
    explicit JavaEncryptionSession(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> mImpl;
};

} // namespace native::auth
