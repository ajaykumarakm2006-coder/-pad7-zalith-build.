#include "native/auth/java_encryption_session.hpp"

#include "native/auth/java_server_hash.hpp"
#include "native/protocol/java_var_int.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

namespace native::auth {
namespace {

constexpr int RsaKeyBits = 1024;
constexpr std::size_t SharedSecretBytes = 16U;
constexpr std::size_t VerifyTokenBytes = 4U;
constexpr std::size_t MaxEncryptedRsaBytes = 512U;
constexpr std::size_t MaxServerIdBytes = 20U;

[[nodiscard]] std::string opensslError(char const* operation) {
    const unsigned long code = ERR_get_error();
    if (code == 0UL) {
        return std::string(operation) + " failed";
    }
    std::array<char, 256> message{};
    ERR_error_string_n(code, message.data(), message.size());
    return std::string(operation) + " failed: " + message.data();
}

void appendVarInt(std::vector<std::uint8_t>& out, std::int32_t value) {
    auto encoded = protocol::encodeVarInt(value);
    out.insert(out.end(), encoded.begin(), encoded.end());
}

void appendByteArray(std::vector<std::uint8_t>& out, std::span<std::uint8_t const> bytes) {
    if (bytes.size() > static_cast<std::size_t>(INT_MAX)) {
        return;
    }
    appendVarInt(out, static_cast<std::int32_t>(bytes.size()));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

[[nodiscard]] bool rsaPkcs1Decrypt(
    EVP_PKEY* privateKey,
    std::span<std::uint8_t const> encrypted,
    std::vector<std::uint8_t>& plaintext,
    std::string& error
) {
    if (privateKey == nullptr || encrypted.empty() ||
        encrypted.size() > MaxEncryptedRsaBytes ||
        encrypted.size() > static_cast<std::size_t>(INT_MAX)) {
        error = "RSA ciphertext length is invalid";
        return false;
    }

    ERR_clear_error();
    EVP_PKEY_CTX* rawContext = EVP_PKEY_CTX_new(privateKey, nullptr);
    if (rawContext == nullptr) {
        error = opensslError("EVP_PKEY_CTX_new");
        return false;
    }
    const auto freeContext = [](EVP_PKEY_CTX* context) { EVP_PKEY_CTX_free(context); };
    std::unique_ptr<EVP_PKEY_CTX, decltype(freeContext)> context(rawContext, freeContext);

    if (EVP_PKEY_decrypt_init(context.get()) <= 0 ||
        EVP_PKEY_CTX_set_rsa_padding(context.get(), RSA_PKCS1_PADDING) <= 0) {
        error = opensslError("RSA PKCS#1 decrypt initialization");
        return false;
    }

    std::size_t outputBytes = 0U;
    if (EVP_PKEY_decrypt(
            context.get(), nullptr, &outputBytes, encrypted.data(), encrypted.size()
        ) <= 0) {
        error = opensslError("RSA ciphertext size query");
        return false;
    }
    if (outputBytes == 0U || outputBytes > MaxEncryptedRsaBytes) {
        error = "RSA plaintext size is outside the allowed range";
        return false;
    }

    plaintext.resize(outputBytes);
    if (EVP_PKEY_decrypt(
            context.get(), plaintext.data(), &outputBytes, encrypted.data(), encrypted.size()
        ) <= 0) {
        plaintext.clear();
        error = opensslError("RSA PKCS#1 decrypt");
        return false;
    }
    plaintext.resize(outputBytes);
    return true;
}

[[nodiscard]] bool initializeCipher(
    EVP_CIPHER_CTX* context,
    std::array<std::uint8_t, SharedSecretBytes> const& secret,
    bool encrypting,
    std::string& error
) {
    if (context == nullptr) {
        error = "AES cipher context allocation failed";
        return false;
    }

    ERR_clear_error();
    const int initialized = encrypting
        ? EVP_EncryptInit_ex(context, EVP_aes_128_cfb8(), nullptr, secret.data(), secret.data())
        : EVP_DecryptInit_ex(context, EVP_aes_128_cfb8(), nullptr, secret.data(), secret.data());
    if (initialized != 1) {
        error = opensslError("AES-128-CFB8 initialization");
        return false;
    }
    return true;
}

[[nodiscard]] bool updateCipher(
    EVP_CIPHER_CTX* context,
    std::span<std::uint8_t const> input,
    std::vector<std::uint8_t>& output,
    bool encrypting,
    std::string& error
) {
    if (context == nullptr) {
        error = "AES cipher is not initialized";
        return false;
    }
    if (input.size() > static_cast<std::size_t>(INT_MAX)) {
        error = "AES input chunk exceeds the supported size";
        return false;
    }
    if (input.empty()) {
        output.clear();
        error.clear();
        return true;
    }

    output.resize(input.size() + EVP_MAX_BLOCK_LENGTH);
    int outputBytes = 0;
    ERR_clear_error();
    const int result = encrypting
        ? EVP_EncryptUpdate(
            context,
            output.data(),
            &outputBytes,
            input.data(),
            static_cast<int>(input.size())
        )
        : EVP_DecryptUpdate(
            context,
            output.data(),
            &outputBytes,
            input.data(),
            static_cast<int>(input.size())
        );
    if (result != 1 || outputBytes < 0 ||
        static_cast<std::size_t>(outputBytes) != input.size()) {
        output.clear();
        error = opensslError(encrypting ? "AES-128-CFB8 encryption" : "AES-128-CFB8 decryption");
        return false;
    }

    output.resize(static_cast<std::size_t>(outputBytes));
    error.clear();
    return true;
}

} // namespace

struct JavaEncryptionSession::Impl {
    std::string serverId;
    EVP_PKEY* keyPair{nullptr};
    std::vector<std::uint8_t> publicKey;
    std::array<std::uint8_t, VerifyTokenBytes> token{};
    std::array<std::uint8_t, SharedSecretBytes> sharedSecret{};
    EVP_CIPHER_CTX* encryptContext{nullptr};
    EVP_CIPHER_CTX* decryptContext{nullptr};
    bool enabled{false};

    ~Impl() {
        EVP_CIPHER_CTX_free(encryptContext);
        EVP_CIPHER_CTX_free(decryptContext);
        EVP_PKEY_free(keyPair);
        OPENSSL_cleanse(token.data(), token.size());
        OPENSSL_cleanse(sharedSecret.data(), sharedSecret.size());
        if (!publicKey.empty()) {
            OPENSSL_cleanse(publicKey.data(), publicKey.size());
        }
    }
};

JavaEncryptionSession::JavaEncryptionSession(std::unique_ptr<Impl> impl)
    : mImpl(std::move(impl)) {}

JavaEncryptionSession::~JavaEncryptionSession() = default;

std::unique_ptr<JavaEncryptionSession> JavaEncryptionSession::create(
    std::string server_id,
    std::string& error
) {
    if (server_id.size() > MaxServerIdBytes) {
        error = "Java server ID exceeds the protocol limit";
        return nullptr;
    }

    auto impl = std::make_unique<Impl>();
    impl->serverId = std::move(server_id);

    ERR_clear_error();
    EVP_PKEY_CTX* rawKeyContext = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
    if (rawKeyContext == nullptr) {
        error = opensslError("RSA key-generation context");
        return nullptr;
    }
    const auto freeKeyContext = [](EVP_PKEY_CTX* context) { EVP_PKEY_CTX_free(context); };
    std::unique_ptr<EVP_PKEY_CTX, decltype(freeKeyContext)> keyContext(rawKeyContext, freeKeyContext);

    if (EVP_PKEY_keygen_init(keyContext.get()) <= 0 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(keyContext.get(), RsaKeyBits) <= 0 ||
        EVP_PKEY_keygen(keyContext.get(), &impl->keyPair) <= 0) {
        error = opensslError("RSA key generation");
        return nullptr;
    }

    const int publicKeyBytes = i2d_PUBKEY(impl->keyPair, nullptr);
    if (publicKeyBytes <= 0 ||
        static_cast<std::size_t>(publicKeyBytes) > MaxEncryptedRsaBytes) {
        error = opensslError("DER public-key size");
        return nullptr;
    }
    impl->publicKey.resize(static_cast<std::size_t>(publicKeyBytes));
    unsigned char* publicKeyCursor = impl->publicKey.data();
    if (i2d_PUBKEY(impl->keyPair, &publicKeyCursor) != publicKeyBytes) {
        error = opensslError("DER public-key encoding");
        return nullptr;
    }

    if (RAND_bytes(impl->token.data(), static_cast<int>(impl->token.size())) != 1) {
        error = opensslError("secure verify-token generation");
        return nullptr;
    }

    error.clear();
    return std::unique_ptr<JavaEncryptionSession>(
        new JavaEncryptionSession(std::move(impl))
    );
}

std::vector<std::uint8_t> JavaEncryptionSession::buildEncryptionRequestPacket() const {
    std::vector<std::uint8_t> packet;
    packet.reserve(16U + mImpl->serverId.size() + mImpl->publicKey.size() + mImpl->token.size());

    appendVarInt(packet, 1); // Clientbound Login Encryption Request.
    appendVarInt(packet, static_cast<std::int32_t>(mImpl->serverId.size()));
    packet.insert(packet.end(), mImpl->serverId.begin(), mImpl->serverId.end());
    appendByteArray(packet, mImpl->publicKey);
    appendByteArray(packet, mImpl->token);
    packet.push_back(0x01U); // should authenticate through the session server
    return packet;
}

std::span<std::uint8_t const> JavaEncryptionSession::publicKeyDer() const noexcept {
    return mImpl->publicKey;
}

std::span<std::uint8_t const> JavaEncryptionSession::verifyToken() const noexcept {
    return mImpl->token;
}

bool JavaEncryptionSession::acceptEncryptionResponse(
    std::span<std::uint8_t const> encrypted_shared_secret,
    std::span<std::uint8_t const> encrypted_verify_token,
    std::string& server_hash,
    std::string& error
) {
    if (mImpl->enabled) {
        error = "Java encryption response was already accepted";
        return false;
    }

    std::vector<std::uint8_t> decryptedSecret;
    std::vector<std::uint8_t> decryptedToken;
    if (!rsaPkcs1Decrypt(mImpl->keyPair, encrypted_shared_secret, decryptedSecret, error)) {
        return false;
    }
    if (!rsaPkcs1Decrypt(mImpl->keyPair, encrypted_verify_token, decryptedToken, error)) {
        OPENSSL_cleanse(decryptedSecret.data(), decryptedSecret.size());
        return false;
    }

    const bool validSecret = decryptedSecret.size() == mImpl->sharedSecret.size();
    const bool validToken = decryptedToken.size() == mImpl->token.size() &&
        CRYPTO_memcmp(decryptedToken.data(), mImpl->token.data(), mImpl->token.size()) == 0;
    if (!validSecret || !validToken) {
        OPENSSL_cleanse(decryptedSecret.data(), decryptedSecret.size());
        OPENSSL_cleanse(decryptedToken.data(), decryptedToken.size());
        error = "Java Encryption Response failed shared-secret or verify-token validation";
        return false;
    }

    std::copy(decryptedSecret.begin(), decryptedSecret.end(), mImpl->sharedSecret.begin());
    OPENSSL_cleanse(decryptedSecret.data(), decryptedSecret.size());
    OPENSSL_cleanse(decryptedToken.data(), decryptedToken.size());

    EVP_CIPHER_CTX* rawEncryptContext = EVP_CIPHER_CTX_new();
    EVP_CIPHER_CTX* rawDecryptContext = EVP_CIPHER_CTX_new();
    if (rawEncryptContext == nullptr || rawDecryptContext == nullptr) {
        EVP_CIPHER_CTX_free(rawEncryptContext);
        EVP_CIPHER_CTX_free(rawDecryptContext);
        OPENSSL_cleanse(mImpl->sharedSecret.data(), mImpl->sharedSecret.size());
        error = opensslError("AES cipher context allocation");
        return false;
    }

    if (!initializeCipher(rawEncryptContext, mImpl->sharedSecret, true, error) ||
        !initializeCipher(rawDecryptContext, mImpl->sharedSecret, false, error)) {
        EVP_CIPHER_CTX_free(rawEncryptContext);
        EVP_CIPHER_CTX_free(rawDecryptContext);
        OPENSSL_cleanse(mImpl->sharedSecret.data(), mImpl->sharedSecret.size());
        return false;
    }

    mImpl->encryptContext = rawEncryptContext;
    mImpl->decryptContext = rawDecryptContext;
    server_hash = minecraftJavaServerHash(
        mImpl->serverId,
        mImpl->sharedSecret,
        mImpl->publicKey
    );
    mImpl->enabled = true;
    error.clear();
    return true;
}

bool JavaEncryptionSession::encrypt(
    std::span<std::uint8_t const> plaintext,
    std::vector<std::uint8_t>& ciphertext,
    std::string& error
) {
    if (!mImpl->enabled) {
        error = "Java encryption has not been enabled";
        return false;
    }
    return updateCipher(
        mImpl->encryptContext, plaintext, ciphertext, true, error
    );
}

bool JavaEncryptionSession::decrypt(
    std::span<std::uint8_t const> ciphertext,
    std::vector<std::uint8_t>& plaintext,
    std::string& error
) {
    if (!mImpl->enabled) {
        error = "Java encryption has not been enabled";
        return false;
    }
    return updateCipher(
        mImpl->decryptContext, ciphertext, plaintext, false, error
    );
}

bool JavaEncryptionSession::isEnabled() const noexcept {
    return mImpl && mImpl->enabled;
}

} // namespace native::auth
