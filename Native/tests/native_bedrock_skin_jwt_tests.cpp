#include "native/auth/bedrock_skin_jwt.hpp"
#include "native/json/value.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/x509.h>

namespace {

using native::auth::BedrockSkinJwtInput;
using native::auth::buildBedrockSkinJwt;

void check(bool condition, std::string const& message) {
    if (!condition) throw std::runtime_error(message);
}

std::string base64UrlDecode(std::string_view encoded) {
    std::string normalized;
    normalized.reserve(encoded.size() + 3U);
    for (char value : encoded) {
        if (value == '-') normalized.push_back('+');
        else if (value == '_') normalized.push_back('/');
        else normalized.push_back(value);
    }
    while (normalized.size() % 4U != 0U) normalized.push_back('=');
    std::vector<unsigned char> bytes((normalized.size() / 4U) * 3U);
    const int decoded = EVP_DecodeBlock(
        bytes.data(),
        reinterpret_cast<unsigned char const*>(normalized.data()),
        static_cast<int>(normalized.size())
    );
    check(decoded >= 0, "test could not base64url-decode JWT");
    std::size_t size = static_cast<std::size_t>(decoded);
    if (!normalized.empty() && normalized.back() == '=') --size;
    if (normalized.size() > 1U && normalized[normalized.size() - 2U] == '=') --size;
    return std::string(reinterpret_cast<char const*>(bytes.data()), size);
}

std::vector<std::uint8_t> base64Decode(std::string_view encoded) {
    std::vector<std::uint8_t> bytes((encoded.size() / 4U) * 3U);
    const int decoded = EVP_DecodeBlock(
        bytes.data(),
        reinterpret_cast<unsigned char const*>(encoded.data()),
        static_cast<int>(encoded.size())
    );
    check(decoded >= 0, "test could not base64-decode x5u");
    std::size_t size = static_cast<std::size_t>(decoded);
    if (!encoded.empty() && encoded.back() == '=') --size;
    if (encoded.size() > 1U && encoded[encoded.size() - 2U] == '=') --size;
    bytes.resize(size);
    return bytes;
}

EVP_PKEY* makeP384Key() {
    EVP_PKEY_CTX* context = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
    check(context != nullptr, "could not allocate P-384 keygen context");
    check(EVP_PKEY_keygen_init(context) > 0, "P-384 keygen init failed");
    check(EVP_PKEY_CTX_set_ec_paramgen_curve_nid(context, NID_secp384r1) > 0,
        "P-384 curve selection failed");
    EVP_PKEY* key = nullptr;
    check(EVP_PKEY_keygen(context, &key) > 0, "P-384 key generation failed");
    EVP_PKEY_CTX_free(context);
    return key;
}

BedrockSkinJwtInput validInput() {
    BedrockSkinJwtInput input;
    input.third_party_name = "NativePlayer";
    input.server_address = "localhost:25565";
    input.device_id = "12345678-1234-4abc-8def-1234567890ab";
    input.self_signed_id = "aabbccdd-eeff-4011-8233-445566778899";
    input.device_model = "Native C++ test client";
    input.device_type = "Windows10";
    input.game_version = "1.26.60";
    input.geometry_identifier = "geometry.humanoid.custom";
    input.geometry_json =
        R"({"format_version":"1.12.0","minecraft:geometry":[{"description":{"identifier":"geometry.humanoid.custom","texture_width":64,"texture_height":64},"bones":[]}]})";
    input.skin_width = 64U;
    input.skin_height = 64U;
    input.skin_rgba.resize(64U * 64U * 4U);
    for (std::size_t i = 0U; i < input.skin_rgba.size(); ++i) {
        input.skin_rgba[i] = static_cast<std::uint8_t>((i * 17U) & 0xFFU);
    }
    return input;
}

void testBuildsSignedEs384JwtWithViaBedrockClaims() {
    EVP_PKEY* key = makeP384Key();
    BedrockSkinJwtInput input = validInput();
    std::string jwt;
    std::string error;
    check(buildBedrockSkinJwt(key, input, jwt, error),
        "valid Bedrock skin JWT generation failed: " + error);
    check(!jwt.empty(), "generated skin JWT is empty");

    const auto first = jwt.find('.');
    const auto second = jwt.find('.', first + 1U);
    check(first != std::string::npos && second != std::string::npos &&
        jwt.find('.', second + 1U) == std::string::npos,
        "generated skin JWT is not a compact three-part token");
    const std::string headerJson = base64UrlDecode(std::string_view(jwt).substr(0U, first));
    const std::string payloadJson = base64UrlDecode(
        std::string_view(jwt).substr(first + 1U, second - first - 1U)
    );
    native::json::Value header;
    native::json::Value payload;
    check(native::json::parse(headerJson, header, error), "JWT header JSON is invalid");
    check(native::json::parse(payloadJson, payload, error), "JWT payload JSON is invalid");

    std::string_view algorithm;
    std::string_view x5u;
    check(header.find("alg") != nullptr && header.find("alg")->asString(algorithm) &&
        algorithm == "ES384", "JWT signing algorithm was not ES384");
    check(header.find("x5u") != nullptr && header.find("x5u")->asString(x5u) &&
        !x5u.empty(), "JWT did not include session public key x5u");

    std::string_view playerName;
    std::string_view serverAddress;
    std::string_view deviceId;
    std::string_view selfSignedId;
    check(payload.find("ThirdPartyName") != nullptr &&
        payload.find("ThirdPartyName")->asString(playerName) &&
        playerName == input.third_party_name, "ThirdPartyName claim mismatch");
    check(payload.find("ServerAddress") != nullptr &&
        payload.find("ServerAddress")->asString(serverAddress) &&
        serverAddress == input.server_address, "ServerAddress claim mismatch");
    check(payload.find("DeviceId") != nullptr &&
        payload.find("DeviceId")->asString(deviceId) &&
        deviceId == "1234567812344abc8def1234567890ab", "DeviceId claim was not normalized");
    check(payload.find("SelfSignedId") != nullptr &&
        payload.find("SelfSignedId")->asString(selfSignedId) &&
        selfSignedId == input.self_signed_id, "SelfSignedId claim mismatch");

    auto publicDer = base64Decode(x5u);
    const unsigned char* cursor = publicDer.data();
    EVP_PKEY* publicKey = d2i_PUBKEY(nullptr, &cursor, static_cast<long>(publicDer.size()));
    check(publicKey != nullptr && cursor == publicDer.data() + publicDer.size(),
        "JWT x5u is not a public key DER value");

    const std::string signingInput = jwt.substr(0U, second);
    const auto rawSignatureString = base64UrlDecode(std::string_view(jwt).substr(second + 1U));
    check(rawSignatureString.size() == 96U, "ES384 JWT signature is not 96-byte JOSE format");

    BIGNUM* r = BN_bin2bn(
        reinterpret_cast<unsigned char const*>(rawSignatureString.data()), 48, nullptr
    );
    BIGNUM* s = BN_bin2bn(
        reinterpret_cast<unsigned char const*>(rawSignatureString.data() + 48), 48, nullptr
    );
    ECDSA_SIG* derSignature = ECDSA_SIG_new();
    check(r != nullptr && s != nullptr && derSignature != nullptr &&
        ECDSA_SIG_set0(derSignature, r, s) == 1,
        "could not convert JOSE R||S signature for verification");
    const int derLength = i2d_ECDSA_SIG(derSignature, nullptr);
    std::vector<unsigned char> der(static_cast<std::size_t>(derLength));
    unsigned char* derCursor = der.data();
    check(i2d_ECDSA_SIG(derSignature, &derCursor) == derLength,
        "could not encode DER ECDSA signature");
    ECDSA_SIG_free(derSignature);

    EVP_MD_CTX* verifyContext = EVP_MD_CTX_new();
    check(verifyContext != nullptr, "could not allocate JWT verifier context");
    check(EVP_DigestVerifyInit(verifyContext, nullptr, EVP_sha384(), nullptr, publicKey) == 1,
        "could not initialize ES384 verification");
    check(EVP_DigestVerify(
        verifyContext, der.data(), der.size(),
        reinterpret_cast<unsigned char const*>(signingInput.data()), signingInput.size()
    ) == 1, "generated Bedrock skin JWT signature did not verify");
    EVP_MD_CTX_free(verifyContext);
    EVP_PKEY_free(publicKey);
    EVP_PKEY_free(key);
    native::json::cleanse(header);
    native::json::cleanse(payload);
}

void testRejectsWrongCurveAndMalformedSkinInput() {
    EVP_PKEY_CTX* context = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
    check(context != nullptr && EVP_PKEY_keygen_init(context) > 0 &&
        EVP_PKEY_CTX_set_ec_paramgen_curve_nid(context, NID_X9_62_prime256v1) > 0,
        "test could not initialize wrong-curve key");
    EVP_PKEY* wrongCurve = nullptr;
    check(EVP_PKEY_keygen(context, &wrongCurve) > 0, "test wrong-curve keygen failed");
    EVP_PKEY_CTX_free(context);

    std::string jwt;
    std::string error;
    const auto input = validInput();
    check(!buildBedrockSkinJwt(wrongCurve, input, jwt, error),
        "P-256 key was accepted for ES384 skin JWT");
    EVP_PKEY_free(wrongCurve);

    EVP_PKEY* key = makeP384Key();
    auto malformed = validInput();
    malformed.skin_rgba.pop_back();
    check(!buildBedrockSkinJwt(key, malformed, jwt, error),
        "incomplete raw RGBA skin was accepted");
    malformed = validInput();
    malformed.geometry_json = "not-json";
    check(!buildBedrockSkinJwt(key, malformed, jwt, error),
        "invalid skin geometry JSON was accepted");
    EVP_PKEY_free(key);
}

void testClientRandomIdMatchesViaBedrockFnv1() {
    const auto id = native::auth::bedrockClientRandomId("abc");
    std::uint64_t expected = 0xCBF29CE484222325ULL;
    for (unsigned char byte : std::string_view("abc")) {
        expected *= 1099511628211ULL;
        expected ^= byte;
    }
    check(id == std::bit_cast<std::int64_t>(expected),
        "ClientRandomId does not use ViaBedrock's FNV-1 64-bit algorithm");
}

} // namespace

int main() {
    try {
        testBuildsSignedEs384JwtWithViaBedrockClaims();
        testRejectsWrongCurveAndMalformedSkinInput();
        testClientRandomIdMatchesViaBedrockFnv1();
        std::cout << "Native Bedrock skin JWT tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Bedrock skin JWT tests failed: " << error.what() << '\n';
        return 1;
    }
}
