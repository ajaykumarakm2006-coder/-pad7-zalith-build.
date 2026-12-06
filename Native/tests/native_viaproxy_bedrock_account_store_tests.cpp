#include "native/auth/viaproxy_bedrock_account_store.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/ecdsa.h>
#include <openssl/bn.h>
#include <openssl/pkcs12.h>

namespace {

using native::auth::ViaProxyBedrockAccountStore;
using native::auth::ViaProxyBedrockAccount;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string base64(std::span<std::uint8_t const> bytes) {
    std::string output(((bytes.size() + 2U) / 3U) * 4U, '\0');
    const int written = EVP_EncodeBlock(
        reinterpret_cast<unsigned char*>(output.data()),
        bytes.data(),
        static_cast<int>(bytes.size())
    );
    check(written >= 0, "Base64 encoding failed");
    output.resize(static_cast<std::size_t>(written));
    return output;
}

std::string base64Url(std::span<std::uint8_t const> bytes) {
    std::string encoded = base64(bytes);
    while (!encoded.empty() && encoded.back() == '=') {
        encoded.pop_back();
    }
    for (char& character : encoded) {
        if (character == '+') character = '-';
        else if (character == '/') character = '_';
    }
    return encoded;
}

std::string base64Url(std::string_view value) {
    return base64Url(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(value.data()), value.size()
    ));
}

std::string makeJwt(std::string_view payload) {
    return base64Url(R"({"alg":"ES384"})") + "." +
        base64Url(payload) + ".AA";
}

struct EncodedKeyPair {
    std::string publicKey;
    std::string privateKey;
    std::shared_ptr<EVP_PKEY> key;
};

EncodedKeyPair makeKeyPair(int curveNid) {
    EVP_PKEY_CTX* context = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
    check(context != nullptr, "could not create EC keygen context");
    check(EVP_PKEY_keygen_init(context) > 0, "could not initialize EC keygen");
    check(EVP_PKEY_CTX_set_ec_paramgen_curve_nid(context, curveNid) > 0,
        "could not select EC curve");
    EVP_PKEY* key = nullptr;
    check(EVP_PKEY_keygen(context, &key) > 0, "EC key generation failed");
    EVP_PKEY_CTX_free(context);

    const int publicLength = i2d_PUBKEY(key, nullptr);
    check(publicLength > 0, "could not measure public key DER");
    std::vector<std::uint8_t> publicDer(static_cast<std::size_t>(publicLength));
    unsigned char* publicCursor = publicDer.data();
    check(i2d_PUBKEY(key, &publicCursor) == publicLength,
        "could not encode public key DER");

    PKCS8_PRIV_KEY_INFO* privateInfo = EVP_PKEY2PKCS8(key);
    check(privateInfo != nullptr, "could not convert private key to PKCS#8");
    const int privateLength = i2d_PKCS8_PRIV_KEY_INFO(privateInfo, nullptr);
    check(privateLength > 0, "could not measure private key DER");
    std::vector<std::uint8_t> privateDer(static_cast<std::size_t>(privateLength));
    unsigned char* privateCursor = privateDer.data();
    check(i2d_PKCS8_PRIV_KEY_INFO(privateInfo, &privateCursor) == privateLength,
        "could not encode private key DER");

    EncodedKeyPair pair{
        base64(publicDer),
        base64(privateDer),
        std::shared_ptr<EVP_PKEY>(key, [](EVP_PKEY* value) { EVP_PKEY_free(value); })
    };
    OPENSSL_cleanse(privateDer.data(), privateDer.size());
    PKCS8_PRIV_KEY_INFO_free(privateInfo);
    return pair;
}

std::string jsonString(std::string_view value) {
    std::string output = "\"";
    for (char character : value) {
        if (character == '"' || character == '\\') {
            output.push_back('\\');
            output.push_back(character);
        } else if (character == '\n') {
            output += "\\n";
        } else {
            output.push_back(character);
        }
    }
    output.push_back('"');
    return output;
}

std::string keyPairJson(EncodedKeyPair const& pair) {
    return std::string("{\"algorithm\":\"EC\",\"publicKey\":") +
        jsonString(pair.publicKey) + ",\"privateKey\":" +
        jsonString(pair.privateKey) + "}";
}


std::string makeEs384Jwt(EVP_PKEY* key, std::string_view payload) {
    const std::string header = base64Url(R"({"alg":"ES384"})");
    const std::string signingInput = header + "." + base64Url(payload);

    EVP_MD_CTX* context = EVP_MD_CTX_new();
    check(context != nullptr, "could not allocate ES384 signing context");
    check(EVP_DigestSignInit(context, nullptr, EVP_sha384(), nullptr, key) == 1,
        "could not initialize ES384 signer");

    std::size_t derLength = 0U;
    check(EVP_DigestSign(
        context, nullptr, &derLength,
        reinterpret_cast<unsigned char const*>(signingInput.data()), signingInput.size()
    ) == 1, "ES384 signature size query failed");
    std::vector<std::uint8_t> derSignature(derLength);
    check(EVP_DigestSign(
        context, derSignature.data(), &derLength,
        reinterpret_cast<unsigned char const*>(signingInput.data()), signingInput.size()
    ) == 1, "ES384 signing failed");
    EVP_MD_CTX_free(context);
    derSignature.resize(derLength);

    const unsigned char* cursor = derSignature.data();
    ECDSA_SIG* parsed = d2i_ECDSA_SIG(
        nullptr, &cursor, static_cast<long>(derSignature.size())
    );
    check(parsed != nullptr && cursor == derSignature.data() + derSignature.size(),
        "could not parse DER ES384 signature");
    const BIGNUM* r = nullptr;
    const BIGNUM* signatureS = nullptr;
    ECDSA_SIG_get0(parsed, &r, &signatureS);
    std::array<std::uint8_t, 96> rawSignature{};
    check(r != nullptr && signatureS != nullptr &&
        BN_bn2binpad(r, rawSignature.data(), 48) == 48 &&
        BN_bn2binpad(signatureS, rawSignature.data() + 48, 48) == 48,
        "could not encode ES384 JOSE signature");
    ECDSA_SIG_free(parsed);
    OPENSSL_cleanse(derSignature.data(), derSignature.size());
    const std::string encodedSignature = base64Url(rawSignature);
    OPENSSL_cleanse(rawSignature.data(), rawSignature.size());
    return signingInput + "." + encodedSignature;
}

std::string makeBedrockAccountJson(
    EncodedKeyPair const& sessionKey,
    EncodedKeyPair const& deviceKey,
    std::int64_t multiplayerExpiryMs,
    std::string_view xuid = "1234567890",
    std::string_view displayName = "NativePlayer",
    std::string_view multiplayerTokenOverride = {}
) {
    const std::string multiplayerPayload =
        std::string("{\"xname\":") + jsonString(displayName) +
        ",\"xid\":" + jsonString(xuid) + "}";
    const std::string multiplayerToken = multiplayerTokenOverride.empty()
        ? makeJwt(multiplayerPayload) : std::string(multiplayerTokenOverride);
    const std::string mojangJwt = makeJwt(R"({"identityPublicKey":"placeholder"})");
    const std::string identityJwt = makeJwt(R"({"extraData":{"displayName":"NativePlayer"}})");

    return std::string("{") +
        "\"accountType\":" + jsonString(ViaProxyBedrockAccountStore::BedrockAccountType) + "," +
        "\"deviceId\":\"12345678-1234-4abc-8def-1234567890ab\"," +
        "\"deviceType\":\"Android\"," +
        "\"deviceKeyPair\":" + keyPairJson(deviceKey) + "," +
        "\"sessionKeyPair\":" + keyPairJson(sessionKey) + "," +
        "\"msaApplicationConfig\":{\"_saveVersion\":1,\"clientId\":\"0000000048183522\",\"scope\":\"XboxLive.signin XboxLive.offline_access\",\"environment\":\"LIVE\"}," +
        "\"msaToken\":{\"_saveVersion\":1,\"expireTimeMs\":4102444800000,\"accessToken\":\"fake-access-token\",\"refreshToken\":\"fake-refresh-token\"}," +
        "\"minecraftMultiplayerToken\":{\"_saveVersion\":1,\"expireTimeMs\":" +
            std::to_string(multiplayerExpiryMs) + ",\"token\":" + jsonString(multiplayerToken) + "}," +
        "\"minecraftCertificateChain\":{\"_saveVersion\":1,\"mojangJwt\":" +
            jsonString(mojangJwt) + ",\"identityJwt\":" + jsonString(identityJwt) + "}" +
        "}";
}

std::string makeSavesJson(std::string const& bedrockAccount) {
    return std::string("{\"accountsV4\":[") +
        "{\"accountType\":\"net.raphimc.viaproxy.saves.impl.accounts.MicrosoftAccount\",\"name\":\"ignored\"}," +
        bedrockAccount + "]}";
}

void testLoadsExistingViaProxyBedrockAccountAndKeepsOriginalIndex() {
    const auto sessionKey = makeKeyPair(NID_secp384r1);
    const auto deviceKey = makeKeyPair(NID_X9_62_prime256v1);
    const auto accountJson = makeBedrockAccountJson(
        sessionKey, deviceKey, 4'102'444'800'000LL
    );

    ViaProxyBedrockAccountStore store;
    std::string error;
    check(store.loadFromJson(makeSavesJson(accountJson), error),
        "valid ViaProxy saves JSON failed to load: " + error);
    check(store.accounts().size() == 1U,
        "ViaProxy importer did not select exactly the BedrockAccount record");

    const ViaProxyBedrockAccount* account = store.findBySavedIndex(1U);
    check(account != nullptr, "saved account index was not preserved");
    check(account->display_name == "NativePlayer",
        "Bedrock display name was not extracted from the saved multiplayer JWT");
    check(account->xuid == "1234567890",
        "Bedrock XUID was not extracted from the saved multiplayer JWT");
    check(account->bedrock_uuid.size() == 36U,
        "Bedrock UUID was not derived from its saved XUID");
    check(account->device_id == "12345678-1234-4abc-8def-1234567890ab",
        "saved Bedrock device ID was not preserved");
    check(account->session_key_pair != nullptr &&
        EVP_PKEY_get_bits(account->session_key_pair.get()) == 384,
        "P-384 session private key was not loaded");
    check(account->device_key_pair != nullptr &&
        EVP_PKEY_get_bits(account->device_key_pair.get()) == 256,
        "P-256 device private key was not loaded");
    check(account->hasRefreshToken() && account->hasDeviceSigningKey(),
        "saved MSA refresh token or device signing key was not retained");
    check(account->msa_client_id == "0000000048183522",
        "saved MSA application client ID was not retained");
    check(account->multiplayerTokenUsable(1'700'000'000'000LL),
        "unexpired multiplayer token was incorrectly rejected");
    check(!account->multiplayerToken().empty() &&
        !account->mojangJwt().empty() && !account->identityJwt().empty(),
        "saved Bedrock token/certificate values were not imported");

    const auto material = account->makeLoginMaterial(
        makeJwt(R"({"SkinId":"test"})"),
        1'700'000'000'000LL,
        error
    );
    check(material.has_value(), "saved Bedrock account could not make login material: " + error);
    check(material->authentication_type == native::auth::BedrockAuthenticationType::full,
        "unverified multiplayer token was not classified as Full auth");
    check(material->multiplayer_token_expires_at_unix_ms == 4'102'444'800'000LL,
        "multiplayer token expiry was not preserved");
}

void testExpiredAccountCanBeImportedButCannotBeUsedForLogin() {
    const auto sessionKey = makeKeyPair(NID_secp384r1);
    const auto deviceKey = makeKeyPair(NID_X9_62_prime256v1);
    const auto accountJson = makeBedrockAccountJson(
        sessionKey, deviceKey, 1'600'000'000'000LL
    );

    ViaProxyBedrockAccountStore store;
    std::string error;
    check(store.loadFromJson(makeSavesJson(accountJson), error),
        "expired saved account should remain importable for later refresh");
    const auto* account = store.findBySavedIndex(1U);
    check(account != nullptr, "expired saved account was dropped");
    check(!account->multiplayerTokenUsable(1'700'000'000'000LL),
        "expired multiplayer token was considered usable");
    check(!account->makeLoginMaterial(
        makeJwt(R"({"SkinId":"test"})"), 1'700'000'000'000LL, error
    ).has_value(), "expired Bedrock token was used for login");
}

void testRejectsMalformedBedrockKeypairAndKeepsPreviousStore() {
    const auto sessionKey = makeKeyPair(NID_secp384r1);
    const auto deviceKey = makeKeyPair(NID_X9_62_prime256v1);
    const auto validJson = makeSavesJson(
        makeBedrockAccountJson(sessionKey, deviceKey, 4'102'444'800'000LL)
    );

    ViaProxyBedrockAccountStore store;
    std::string error;
    check(store.loadFromJson(validJson, error), "valid account setup failed: " + error);
    check(store.accounts().size() == 1U, "valid account setup returned wrong count");

    std::string malformed = makeBedrockAccountJson(
        sessionKey, deviceKey, 4'102'444'800'000LL
    );
    const auto marker = malformed.find("\"privateKey\":");
    check(marker != std::string::npos, "test could not locate session private key");
    const auto valueStart = malformed.find('"', marker + 13U);
    const auto valueEnd = malformed.find('"', valueStart + 1U);
    check(valueStart != std::string::npos && valueEnd != std::string::npos,
        "test could not isolate encoded private key");
    malformed.replace(valueStart + 1U, valueEnd - valueStart - 1U, "not-base64");

    check(!store.loadFromJson(makeSavesJson(malformed), error),
        "malformed Bedrock keypair was accepted");
    check(store.accounts().size() == 1U,
        "failed reload partially replaced the previous account store");
}


void testSessionSignedMultiplayerTokenUsesSelfSignedAuthentication() {
    const auto sessionKey = makeKeyPair(NID_secp384r1);
    const auto deviceKey = makeKeyPair(NID_X9_62_prime256v1);
    const std::string payload =
        R"({"xname":"NativePlayer","xid":"1234567890"})";
    const std::string signedToken = makeEs384Jwt(sessionKey.key.get(), payload);
    const auto accountJson = makeBedrockAccountJson(
        sessionKey,
        deviceKey,
        4'102'444'800'000LL,
        "1234567890",
        "NativePlayer",
        signedToken
    );

    ViaProxyBedrockAccountStore store;
    std::string error;
    check(store.loadFromJson(makeSavesJson(accountJson), error),
        "signed saved Bedrock account failed to load: " + error);
    const auto* account = store.findBySavedIndex(1U);
    check(account != nullptr, "signed saved account index was not preserved");

    const auto material = account->makeLoginMaterial(
        makeJwt(R"({"SkinId":"test"})"),
        1'700'000'000'000LL,
        error
    );
    check(material.has_value(), "signed multiplayer token could not make login material: " + error);
    check(material->authentication_type == native::auth::BedrockAuthenticationType::self_signed,
        "session-key-signed multiplayer JWT was not classified as SelfSigned");
}

void testMalformedSavesJsonFailsClosed() {
    ViaProxyBedrockAccountStore store;
    std::string error;
    check(!store.loadFromJson("{\"accountsV4\":[", error),
        "truncated saves JSON was accepted");
    check(!store.loadFromJson("{\"accounts\":[]}", error),
        "JSON without accountsV4 was accepted");
    check(!store.loadFromJson("{\"accountsV4\":[] , \"accountsV4\":[]}", error),
        "JSON with duplicate accountsV4 keys was accepted");
}

} // namespace

int main() {
    try {
        testLoadsExistingViaProxyBedrockAccountAndKeepsOriginalIndex();
        testExpiredAccountCanBeImportedButCannotBeUsedForLogin();
        testRejectsMalformedBedrockKeypairAndKeepsPreviousStore();
        testSessionSignedMultiplayerTokenUsesSelfSignedAuthentication();
        testMalformedSavesJsonFailsClosed();
        std::cout << "Native ViaProxy Bedrock account store tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native ViaProxy Bedrock account store tests failed: " << error.what() << '\n';
        return 1;
    }
}
