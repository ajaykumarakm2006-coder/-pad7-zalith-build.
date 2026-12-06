#include "native/auth/java_encryption_session.hpp"
#include "native/auth/java_server_hash.hpp"
#include "native/protocol/java_var_int.hpp"

#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

namespace {

using native::auth::JavaEncryptionSession;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::uint32_t readVarInt(std::span<std::uint8_t const> bytes, std::size_t& offset) {
    std::uint32_t value = 0U;
    unsigned int shift = 0U;
    for (unsigned int i = 0U; i < 5U; ++i) {
        check(offset < bytes.size(), "unexpected end of VarInt");
        const std::uint8_t byte = bytes[offset++];
        value |= static_cast<std::uint32_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            return value;
        }
        shift += 7U;
    }
    throw std::runtime_error("overlong VarInt");
}

std::vector<std::uint8_t> readByteArray(
    std::span<std::uint8_t const> bytes,
    std::size_t& offset
) {
    const auto length = readVarInt(bytes, offset);
    check(length <= bytes.size() - offset, "byte array exceeds its packet");
    std::vector<std::uint8_t> value(
        bytes.begin() + static_cast<std::ptrdiff_t>(offset),
        bytes.begin() + static_cast<std::ptrdiff_t>(offset + length)
    );
    offset += length;
    return value;
}

std::vector<std::uint8_t> rsaEncrypt(
    std::span<std::uint8_t const> publicKeyDer,
    std::span<std::uint8_t const> plaintext
) {
    const unsigned char* cursor = publicKeyDer.data();
    EVP_PKEY* key = d2i_PUBKEY(
        nullptr,
        &cursor,
        static_cast<long>(publicKeyDer.size())
    );
    check(key != nullptr, "could not parse server RSA public key");

    EVP_PKEY_CTX* context = EVP_PKEY_CTX_new(key, nullptr);
    EVP_PKEY_free(key);
    check(context != nullptr, "could not allocate client RSA context");

    bool initialized =
        EVP_PKEY_encrypt_init(context) > 0 &&
        EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PADDING) > 0;
    check(initialized, "could not initialize client RSA PKCS#1 cipher");

    std::size_t outputLength = 0U;
    check(EVP_PKEY_encrypt(
        context, nullptr, &outputLength, plaintext.data(), plaintext.size()
    ) > 0, "RSA encrypted-size query failed");
    std::vector<std::uint8_t> output(outputLength);
    check(EVP_PKEY_encrypt(
        context, output.data(), &outputLength, plaintext.data(), plaintext.size()
    ) > 0, "client RSA encryption failed");
    output.resize(outputLength);
    EVP_PKEY_CTX_free(context);
    return output;
}

std::unique_ptr<JavaEncryptionSession> createSession() {
    std::string error;
    auto session = JavaEncryptionSession::create("", error);
    check(session != nullptr, "RSA session creation failed: " + error);
    return session;
}

void acceptKnownSecret(
    JavaEncryptionSession& session,
    std::array<std::uint8_t, 16> const& secret,
    std::span<std::uint8_t const> token,
    std::string& serverHash
) {
    const auto encryptedSecret = rsaEncrypt(session.publicKeyDer(), secret);
    const auto encryptedToken = rsaEncrypt(session.publicKeyDer(), token);
    std::string error;
    check(session.acceptEncryptionResponse(
        encryptedSecret, encryptedToken, serverHash, error
    ), "valid Encryption Response was rejected: " + error);
}

void testEncryptionRequestHasExpectedFields() {
    auto session = createSession();
    const auto packet = session->buildEncryptionRequestPacket();
    std::size_t offset = 0U;
    check(readVarInt(packet, offset) == 1U, "wrong Encryption Request packet ID");
    check(readVarInt(packet, offset) == 0U, "vanilla server ID should be empty");

    const auto publicKey = readByteArray(packet, offset);
    const auto verifyToken = readByteArray(packet, offset);
    check(publicKey == std::vector<std::uint8_t>(
        session->publicKeyDer().begin(), session->publicKeyDer().end()
    ), "Encryption Request did not include the session public key");
    check(verifyToken == std::vector<std::uint8_t>(
        session->verifyToken().begin(), session->verifyToken().end()
    ), "Encryption Request did not include the generated verify token");
    check(offset + 1U == packet.size() && packet[offset] == 1U,
        "Encryption Request did not require online authentication");
}

void testRsaResponseValidationAndSignedServerHash() {
    auto session = createSession();
    std::array<std::uint8_t, 16> secret{};
    for (std::size_t i = 0U; i < secret.size(); ++i) {
        secret[i] = static_cast<std::uint8_t>(i * 7U + 3U);
    }

    std::string serverHash;
    acceptKnownSecret(*session, secret, session->verifyToken(), serverHash);
    check(session->isEnabled(), "valid Encryption Response did not enable AES");
    const auto expected = native::auth::minecraftJavaServerHash(
        "", secret, session->publicKeyDer()
    );
    check(serverHash == expected, "Encryption Response returned the wrong server hash");
}

void testAesCfb8MaintainsContinuousStateAcrossChunks() {
    auto session = createSession();
    std::array<std::uint8_t, 16> secret{};
    for (std::size_t i = 0U; i < secret.size(); ++i) {
        secret[i] = static_cast<std::uint8_t>(0xA0U + i);
    }
    std::string hash;
    acceptKnownSecret(*session, secret, session->verifyToken(), hash);

    const std::array<std::uint8_t, 5> firstPlain{0x01U, 0x00U, 0x7FU, 0x80U, 0x55U};
    const std::array<std::uint8_t, 7> secondPlain{
        0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U, 0x70U
    };

    std::vector<std::uint8_t> firstCipher;
    std::vector<std::uint8_t> secondCipher;
    std::string error;
    check(session->encrypt(firstPlain, firstCipher, error), "first AES encrypt chunk failed: " + error);
    check(session->encrypt(secondPlain, secondCipher, error), "second AES encrypt chunk failed: " + error);

    std::vector<std::uint8_t> firstRecovered;
    std::vector<std::uint8_t> secondRecovered;
    check(session->decrypt(firstCipher, firstRecovered, error), "first AES decrypt chunk failed: " + error);
    check(session->decrypt(secondCipher, secondRecovered, error), "second AES decrypt chunk failed: " + error);
    check(std::equal(firstPlain.begin(), firstPlain.end(), firstRecovered.begin(), firstRecovered.end()),
        "first AES chunk did not round-trip");
    check(std::equal(secondPlain.begin(), secondPlain.end(), secondRecovered.begin(), secondRecovered.end()),
        "second AES chunk did not round-trip");
}

void testWrongTokenAndSecretLengthAreRejected() {
    {
        auto session = createSession();
        std::array<std::uint8_t, 16> secret{};
        std::array<std::uint8_t, 4> wrongToken{};
        std::string hash;
        const auto encryptedSecret = rsaEncrypt(session->publicKeyDer(), secret);
        const auto encryptedWrongToken = rsaEncrypt(session->publicKeyDer(), wrongToken);
        std::string error;
        check(!session->acceptEncryptionResponse(
            encryptedSecret, encryptedWrongToken, hash, error
        ), "wrong verify token was accepted");
        check(!session->isEnabled(), "AES was enabled after a bad verify token");
    }

    {
        auto session = createSession();
        std::array<std::uint8_t, 15> shortSecret{};
        const auto encryptedSecret = rsaEncrypt(session->publicKeyDer(), shortSecret);
        const auto encryptedToken = rsaEncrypt(session->publicKeyDer(), session->verifyToken());
        std::string hash;
        std::string error;
        check(!session->acceptEncryptionResponse(
            encryptedSecret, encryptedToken, hash, error
        ), "non-16-byte shared secret was accepted");
        check(!session->isEnabled(), "AES was enabled after a short shared secret");
    }
}

void testCipherCannotBeUsedBeforeRsaValidation() {
    auto session = createSession();
    const std::array<std::uint8_t, 1> input{0x42U};
    std::vector<std::uint8_t> output;
    std::string error;
    check(!session->encrypt(input, output, error),
        "outbound AES was usable before an Encryption Response was validated");
    check(!session->decrypt(input, output, error),
        "inbound AES was usable before an Encryption Response was validated");
}

} // namespace

int main() {
    try {
        testEncryptionRequestHasExpectedFields();
        testRsaResponseValidationAndSignedServerHash();
        testAesCfb8MaintainsContinuousStateAcrossChunks();
        testWrongTokenAndSecretLengthAreRejected();
        testCipherCannotBeUsedBeforeRsaValidation();
        std::cout << "Native Java encryption tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Java encryption tests failed: " << error.what() << '\n';
        return 1;
    }
}
