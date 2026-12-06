#include "native/auth/bedrock_skin_jwt.hpp"

#include "native/json/value.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace native::auth {
namespace {

constexpr std::size_t P384CoordinateBytes = 48U;
constexpr std::size_t P384SignatureBytes = P384CoordinateBytes * 2U;
constexpr std::size_t MaxSkinBytes = 4U * 1024U * 1024U;
constexpr std::size_t MaxGeometryBytes = 1024U * 1024U;
constexpr std::size_t MaxJwtBytes = 8U * 1024U * 1024U;

[[nodiscard]] bool validCompactUuid(std::string_view uuid, bool allowHyphens) noexcept {
    std::size_t count = 0U;
    for (char value : uuid) {
        if (value == '-' && allowHyphens) {
            continue;
        }
        const bool hex =
            (value >= '0' && value <= '9') ||
            (value >= 'a' && value <= 'f') ||
            (value >= 'A' && value <= 'F');
        if (!hex) {
            return false;
        }
        ++count;
    }
    return count == 32U;
}

[[nodiscard]] std::string withoutHyphens(std::string_view uuid) {
    std::string result;
    result.reserve(32U);
    for (char value : uuid) {
        if (value != '-') {
            result.push_back(value);
        }
    }
    return result;
}

[[nodiscard]] bool validPlayerName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 16U) {
        return false;
    }
    for (char value : name) {
        if (!((value >= 'A' && value <= 'Z') ||
              (value >= 'a' && value <= 'z') ||
              (value >= '0' && value <= '9') ||
              value == '_')) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::int32_t buildPlatformForDevice(
    std::string_view device_type,
    std::int32_t explicit_platform
) noexcept {
    if (explicit_platform >= 0) {
        return explicit_platform;
    }
    if (device_type == "Android") return 1;
    if (device_type == "iOS") return 2;
    if (device_type == "OSX" || device_type == "macOS") return 3;
    if (device_type == "Amazon") return 4;
    if (device_type == "Windows10" || device_type == "Win32" || device_type == "Windows") return 8;
    if (device_type == "Dedicated") return 9;
    if (device_type == "PlayStation") return 11;
    if (device_type == "Nintendo") return 12;
    if (device_type == "Xbox") return 13;
    if (device_type == "Linux") return 15;
    return -1;
}

[[nodiscard]] std::string jsonEscape(std::string_view value) {
    constexpr char Hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size() + 8U);
    for (char raw : value) {
        const auto byte = static_cast<unsigned char>(raw);
        switch (byte) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (byte < 0x20U) {
                result += "\\u00";
                result.push_back(Hex[(byte >> 4U) & 0x0FU]);
                result.push_back(Hex[byte & 0x0FU]);
            } else {
                result.push_back(static_cast<char>(byte));
            }
            break;
        }
    }
    return result;
}

[[nodiscard]] std::string base64(std::span<std::uint8_t const> bytes) {
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    std::string output(((bytes.size() + 2U) / 3U) * 4U, '\0');
    const int written = EVP_EncodeBlock(
        reinterpret_cast<unsigned char*>(output.data()),
        bytes.data(),
        static_cast<int>(bytes.size())
    );
    if (written < 0) {
        return {};
    }
    output.resize(static_cast<std::size_t>(written));
    return output;
}

[[nodiscard]] std::string base64Url(std::span<std::uint8_t const> bytes) {
    std::string output = base64(bytes);
    while (!output.empty() && output.back() == '=') {
        output.pop_back();
    }
    for (char& value : output) {
        if (value == '+') value = '-';
        else if (value == '/') value = '_';
    }
    return output;
}

[[nodiscard]] std::string base64Url(std::string_view value) {
    return base64Url(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(value.data()), value.size()
    ));
}

[[nodiscard]] bool makeSkinUuid(std::array<std::uint8_t, 16>& bytes) noexcept {
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        return false;
    }
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0FU) | 0x40U);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3FU) | 0x80U);
    return true;
}

[[nodiscard]] std::string uuidString(std::array<std::uint8_t, 16> const& bytes) {
    constexpr char Hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(36U);
    for (std::size_t i = 0U; i < bytes.size(); ++i) {
        if (i == 4U || i == 6U || i == 8U || i == 10U) {
            result.push_back('-');
        }
        result.push_back(Hex[(bytes[i] >> 4U) & 0x0FU]);
        result.push_back(Hex[bytes[i] & 0x0FU]);
    }
    return result;
}

[[nodiscard]] bool validateSessionKey(EVP_PKEY* key, std::string& error) {
    if (key == nullptr || EVP_PKEY_get_base_id(key) != EVP_PKEY_EC ||
        EVP_PKEY_get_bits(key) != 384) {
        error = "Bedrock skin JWT requires a P-384 EC session private key";
        return false;
    }
    std::array<char, 64> group{};
    std::size_t groupLength = 0U;
    if (EVP_PKEY_get_utf8_string_param(
            key, OSSL_PKEY_PARAM_GROUP_NAME,
            group.data(), group.size(), &groupLength
        ) != 1 ||
        std::string_view(group.data(), groupLength) != "secp384r1") {
        error = "Bedrock skin JWT session key is not on secp384r1";
        return false;
    }
    return true;
}

[[nodiscard]] bool signEs384(
    EVP_PKEY* key,
    std::string_view signingInput,
    std::array<std::uint8_t, P384SignatureBytes>& signature,
    std::string& error
) {
    EVP_MD_CTX* rawContext = EVP_MD_CTX_new();
    if (rawContext == nullptr) {
        error = "Unable to allocate ES384 signing context";
        return false;
    }
    const auto freeContext = [](EVP_MD_CTX* context) { EVP_MD_CTX_free(context); };
    std::unique_ptr<EVP_MD_CTX, decltype(freeContext)> context(rawContext, freeContext);

    if (EVP_DigestSignInit(context.get(), nullptr, EVP_sha384(), nullptr, key) != 1) {
        error = "Unable to initialize ES384 signing";
        return false;
    }

    std::size_t derLength = 0U;
    if (EVP_DigestSign(
            context.get(), nullptr, &derLength,
            reinterpret_cast<unsigned char const*>(signingInput.data()),
            signingInput.size()
        ) != 1 ||
        derLength == 0U || derLength > 256U) {
        error = "Unable to measure ES384 signature";
        return false;
    }

    std::vector<std::uint8_t> derSignature(derLength);
    if (EVP_DigestSign(
            context.get(), derSignature.data(), &derLength,
            reinterpret_cast<unsigned char const*>(signingInput.data()),
            signingInput.size()
        ) != 1) {
        OPENSSL_cleanse(derSignature.data(), derSignature.size());
        error = "ES384 signing failed";
        return false;
    }
    derSignature.resize(derLength);
    const unsigned char* cursor = derSignature.data();
    ECDSA_SIG* rawEcdsa = d2i_ECDSA_SIG(
        nullptr, &cursor, static_cast<long>(derSignature.size())
    );
    const bool parsed = rawEcdsa != nullptr &&
        cursor == derSignature.data() + derSignature.size();
    OPENSSL_cleanse(derSignature.data(), derSignature.size());
    if (!parsed) {
        ECDSA_SIG_free(rawEcdsa);
        error = "OpenSSL returned an invalid DER ECDSA signature";
        return false;
    }

    const BIGNUM* r = nullptr;
    const BIGNUM* s = nullptr;
    ECDSA_SIG_get0(rawEcdsa, &r, &s);
    const bool converted =
        r != nullptr && s != nullptr &&
        BN_bn2binpad(r, signature.data(), static_cast<int>(P384CoordinateBytes)) ==
            static_cast<int>(P384CoordinateBytes) &&
        BN_bn2binpad(s, signature.data() + P384CoordinateBytes,
            static_cast<int>(P384CoordinateBytes)) ==
            static_cast<int>(P384CoordinateBytes);
    ECDSA_SIG_free(rawEcdsa);
    if (!converted) {
        OPENSSL_cleanse(signature.data(), signature.size());
        error = "ES384 signature could not be converted to JOSE R||S format";
        return false;
    }
    error.clear();
    return true;
}

[[nodiscard]] bool buildPublicKeyDer(
    EVP_PKEY* key,
    std::vector<std::uint8_t>& der,
    std::string& error
) {
    const int length = i2d_PUBKEY(key, nullptr);
    if (length <= 0 || length > 16'384) {
        error = "Unable to encode Bedrock session public key";
        return false;
    }
    der.resize(static_cast<std::size_t>(length));
    unsigned char* cursor = der.data();
    if (i2d_PUBKEY(key, &cursor) != length) {
        der.clear();
        error = "Unable to encode complete Bedrock session public key";
        return false;
    }
    return true;
}

[[nodiscard]] std::string makeClaims(
    BedrockSkinJwtInput const& input,
    std::string const& skinId
) {
    const std::string geometryBase64 = base64(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(input.geometry_json.data()),
        input.geometry_json.size()
    ));
    const std::string skinDataBase64 = base64(input.skin_rgba);
    constexpr std::string_view engineVersion = "0.0.0";
    const std::string engineBase64 = base64(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(engineVersion.data()),
        engineVersion.size()
    ));
    const std::string patch =
        "{\"geometry\":{\"default\":\"" + jsonEscape(input.geometry_identifier) + "\"}}";
    const std::string patchBase64 = base64(std::span<std::uint8_t const>(
        reinterpret_cast<std::uint8_t const*>(patch.data()), patch.size()
    ));
    const std::string deviceId = withoutHyphens(input.device_id);

    const std::int64_t randomId = bedrockClientRandomId(input.self_signed_id);
    const std::string emptyArray = "[]";
    const auto deviceOs = buildPlatformForDevice(input.device_type, input.build_platform);

    std::string json = "{";
    json += "\"SkinId\":\"" + skinId + "\",";
    json += "\"SkinData\":\"" + skinDataBase64 + "\",";
    json += "\"SkinImageWidth\":" + std::to_string(input.skin_width) + ",";
    json += "\"SkinImageHeight\":" + std::to_string(input.skin_height) + ",";
    json += "\"SkinGeometryData\":\"" + geometryBase64 + "\",";
    json += "\"SkinGeometryDataEngineVersion\":\"" + engineBase64 + "\",";
    json += "\"SkinResourcePatch\":\"" + patchBase64 + "\",";
    json += "\"SkinAnimationData\":\"\",";
    json += "\"SkinColor\":\"#0\",";
    json += "\"PremiumSkin\":false,";
    json += "\"PersonaSkin\":false,";
    json += "\"TrustedSkin\":false,";
    json += "\"OverrideSkin\":false,";
    json += "\"ArmSize\":\"wide\",";
    json += "\"AnimatedImageData\":" + emptyArray + ",";
    json += "\"PersonaPieces\":" + emptyArray + ",";
    json += "\"PieceTintColors\":" + emptyArray + ",";
    json += "\"CapeId\":\"\",";
    json += "\"CapeData\":\"\",";
    json += "\"CapeImageWidth\":0,";
    json += "\"CapeImageHeight\":0,";
    json += "\"CapeOnClassicSkin\":false,";
    json += "\"ServerAddress\":\"" + jsonEscape(input.server_address) + "\",";
    json += "\"ThirdPartyName\":\"" + jsonEscape(input.third_party_name) + "\",";
    json += "\"GameVersion\":\"" + jsonEscape(input.game_version) + "\",";
    json += "\"LanguageCode\":\"en_US\",";
    json += "\"GraphicsMode\":" + std::to_string(input.graphics_mode) + ",";
    json += "\"GuiScale\":" + std::to_string(input.gui_scale) + ",";
    json += "\"UIProfile\":" + std::to_string(input.ui_profile) + ",";
    json += "\"ClientRandomId\":" + std::to_string(randomId) + ",";
    json += "\"SelfSignedId\":\"" + input.self_signed_id + "\",";
    json += "\"IsEditorMode\":false,";
    json += "\"FilterProfanity\":false,";
    json += "\"DeviceId\":\"" + deviceId + "\",";
    json += "\"DeviceModel\":\"" + jsonEscape(input.device_model) + "\",";
    json += "\"DeviceOS\":" + std::to_string(deviceOs) + ",";
    json += "\"CurrentInputMode\":" + std::to_string(input.input_mode) + ",";
    json += "\"DefaultInputMode\":" + std::to_string(input.input_mode) + ",";
    json += "\"MemoryTier\":" + std::to_string(input.memory_tier) + ",";
    json += "\"MaxViewDistance\":" + std::to_string(input.max_view_distance) + ",";
    json += "\"CompatibleWithClientSideChunkGen\":false,";
    json += "\"PlatformType\":0,";
    json += "\"PlatformOfflineId\":\"\",";
    json += "\"PlatformOnlineId\":\"\",";
    json += "\"ClientEditorConnectionIntent\":0,";
    json += "\"ClientIsEditorCapable\":false,";
    json += "\"ProfileHash\":\"\"";
    json += "}";
    return json;
}

} // namespace

std::int64_t bedrockClientRandomId(std::string_view self_signed_id) noexcept {
    constexpr std::uint64_t FnvOffset = 0xCBF29CE484222325ULL;
    constexpr std::uint64_t FnvPrime = 1099511628211ULL;
    std::uint64_t hash = FnvOffset;
    for (char raw : self_signed_id) {
        const auto value = static_cast<unsigned char>(raw);
        hash *= FnvPrime;
        hash ^= static_cast<std::uint64_t>(value);
    }
    return std::bit_cast<std::int64_t>(hash);
}

bool buildBedrockSkinJwt(
    EVP_PKEY* session_key_pair,
    BedrockSkinJwtInput const& input,
    std::string& jwt,
    std::string& error
) {
    jwt.clear();
    if (!validateSessionKey(session_key_pair, error)) {
        return false;
    }
    if (!validPlayerName(input.third_party_name)) {
        error = "Bedrock skin JWT third-party name is invalid";
        return false;
    }
    if (input.server_address.empty() || input.server_address.size() > 1024U ||
        input.game_version.empty() || input.game_version.size() > 64U ||
        input.device_model.empty() || input.device_model.size() > 128U ||
        input.device_type.empty() || input.device_type.size() > 64U) {
        error = "Bedrock skin JWT connection/device metadata is invalid";
        return false;
    }
    if (!validCompactUuid(input.device_id, true) ||
        !validCompactUuid(input.self_signed_id, true)) {
        error = "Bedrock skin JWT device ID or self-signed ID is malformed";
        return false;
    }
    if (input.geometry_identifier != "geometry.humanoid.custom" &&
        input.geometry_identifier != "geometry.humanoid.customSlim") {
        error = "Bedrock skin JWT geometry identifier is unsupported";
        return false;
    }
    if (input.skin_width == 0U || input.skin_height == 0U ||
        input.skin_width > 1024U || input.skin_height > 1024U ||
        static_cast<std::uint64_t>(input.skin_width) * input.skin_height * 4ULL !=
            input.skin_rgba.size() ||
        input.skin_rgba.size() > MaxSkinBytes) {
        error = "Bedrock skin RGBA data does not match its bounded dimensions";
        return false;
    }
    if (input.geometry_json.empty() || input.geometry_json.size() > MaxGeometryBytes) {
        error = "Bedrock skin geometry JSON is empty or too large";
        return false;
    }

    native::json::Value geometry;
    if (!native::json::parse(
            input.geometry_json,
            geometry,
            error,
            native::json::ParseLimits{
                .max_input_bytes = MaxGeometryBytes,
                .max_string_bytes = 64U * 1024U,
                .max_nodes = 32768U,
                .max_depth = 32U
            }
        )) {
        error = "Bedrock skin geometry JSON is invalid: " + error;
        return false;
    }
    const auto* geometryArray = geometry.find("minecraft:geometry");
    bool hasRequestedGeometry = false;
    if (geometryArray != nullptr &&
        geometryArray->type == native::json::Value::Type::array) {
        for (auto const& model : geometryArray->array) {
            const auto* description = model.find("description");
            if (description == nullptr) continue;
            std::string_view identifier;
            if (description->find("identifier") != nullptr &&
                description->find("identifier")->asString(identifier) &&
                identifier == input.geometry_identifier) {
                hasRequestedGeometry = true;
                break;
            }
        }
    }
    native::json::cleanse(geometry);
    if (!hasRequestedGeometry) {
        error = "Bedrock skin geometry does not define the requested model identifier";
        return false;
    }

    const auto deviceOs = buildPlatformForDevice(input.device_type, input.build_platform);
    if (deviceOs < 0 || deviceOs > 255) {
        error = "Bedrock device type is not mapped to a supported BuildPlatform";
        return false;
    }
    if (input.input_mode < 0 || input.input_mode > 5 ||
        input.graphics_mode < 0 || input.graphics_mode > 3 ||
        input.ui_profile < 0 || input.ui_profile > 2 ||
        input.memory_tier < 0 || input.memory_tier > 4 ||
        input.max_view_distance < 0 || input.max_view_distance > 96) {
        error = "Bedrock skin JWT contains an unsupported client/device setting";
        return false;
    }

    std::vector<std::uint8_t> publicDer;
    if (!buildPublicKeyDer(session_key_pair, publicDer, error)) {
        return false;
    }
    std::array<std::uint8_t, 16> skinIdBytes{};
    if (!makeSkinUuid(skinIdBytes)) {
        OPENSSL_cleanse(publicDer.data(), publicDer.size());
        error = "Secure random generation for Bedrock SkinId failed";
        return false;
    }
    const std::string skinId = uuidString(skinIdBytes);
    OPENSSL_cleanse(skinIdBytes.data(), skinIdBytes.size());

    const std::string x5u = base64(publicDer);
    OPENSSL_cleanse(publicDer.data(), publicDer.size());
    if (x5u.empty()) {
        error = "Base64 encoding of Bedrock session public key failed";
        return false;
    }

    const std::string header =
        "{\"alg\":\"ES384\",\"x5u\":\"" + x5u + "\"}";
    const std::string payload = makeClaims(input, skinId);
    if (header.size() + payload.size() > MaxJwtBytes) {
        error = "Bedrock skin JWT exceeds its configured size limit";
        return false;
    }
    const std::string signingInput = base64Url(header) + "." + base64Url(payload);
    std::array<std::uint8_t, P384SignatureBytes> signature{};
    if (!signEs384(session_key_pair, signingInput, signature, error)) {
        return false;
    }
    const std::string encodedSignature = base64Url(signature);
    OPENSSL_cleanse(signature.data(), signature.size());
    jwt = signingInput + "." + encodedSignature;
    if (jwt.size() > MaxJwtBytes) {
        OPENSSL_cleanse(jwt.data(), jwt.size());
        jwt.clear();
        error = "Bedrock skin JWT exceeds its configured size limit";
        return false;
    }
    error.clear();
    return true;
}

} // namespace native::auth
