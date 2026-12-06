#include "native/auth/viaproxy_bedrock_account_store.hpp"

#include "native/json/value.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/pkcs12.h>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace native::auth {
namespace {

constexpr std::size_t MaxSavesBytes = 16U * 1024U * 1024U;
constexpr std::size_t MaxAccountCount = 512U;
constexpr std::size_t MaxEncodedKeyBytes = 16U * 1024U;
constexpr std::size_t MaxJwtBytes = 256U * 1024U;

class JsonWiper final {
public:
    explicit JsonWiper(native::json::Value& value) noexcept : mValue(value) {}
    ~JsonWiper() { native::json::cleanse(mValue); }
    JsonWiper(JsonWiper const&) = delete;
    JsonWiper& operator=(JsonWiper const&) = delete;
private:
    native::json::Value& mValue;
};

[[nodiscard]] bool getString(
    native::json::Value const& object,
    std::string_view key,
    std::string_view& value
) noexcept {
    const auto* item = object.find(key);
    return item != nullptr && item->asString(value);
}

[[nodiscard]] bool getInt64(
    native::json::Value const& object,
    std::string_view key,
    std::int64_t& value
) noexcept {
    const auto* item = object.find(key);
    return item != nullptr && item->asInt64(value);
}

[[nodiscard]] bool decodeBase64(
    std::string_view encoded,
    std::vector<std::uint8_t>& decoded,
    std::string& error
) {
    if (encoded.empty() || encoded.size() > MaxEncodedKeyBytes ||
        encoded.size() % 4U != 0U) {
        error = "ViaProxy EC key has an invalid Base64 length";
        return false;
    }
    std::size_t padding = 0U;
    if (encoded.back() == '=') {
        padding = 1U;
        if (encoded.size() >= 2U && encoded[encoded.size() - 2U] == '=') {
            padding = 2U;
        }
    }
    for (std::size_t i = 0U; i < encoded.size(); ++i) {
        const char value = encoded[i];
        const bool alphaNumeric =
            (value >= 'A' && value <= 'Z') ||
            (value >= 'a' && value <= 'z') ||
            (value >= '0' && value <= '9');
        const bool base64Char = alphaNumeric || value == '+' || value == '/';
        if ((i < encoded.size() - padding && !base64Char) ||
            (i >= encoded.size() - padding && value != '=')) {
            error = "ViaProxy EC key contains invalid Base64 characters";
            return false;
        }
    }

    const std::size_t maxDecoded = (encoded.size() / 4U) * 3U;
    if (maxDecoded > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        error = "ViaProxy EC key exceeds the decoder limit";
        return false;
    }
    decoded.resize(maxDecoded);
    const int result = EVP_DecodeBlock(
        decoded.data(),
        reinterpret_cast<unsigned char const*>(encoded.data()),
        static_cast<int>(encoded.size())
    );
    if (result < 0 || static_cast<std::size_t>(result) < padding) {
        decoded.clear();
        error = "ViaProxy EC key could not be Base64-decoded";
        return false;
    }
    decoded.resize(static_cast<std::size_t>(result) - padding);
    return true;
}

[[nodiscard]] bool decodeBase64Url(
    std::string_view encoded,
    std::vector<std::uint8_t>& decoded,
    std::string& error
) {
    if (encoded.empty() || encoded.size() > MaxJwtBytes ||
        encoded.size() % 4U == 1U) {
        error = "JWT payload has an invalid Base64URL length";
        return false;
    }
    std::string normalized;
    normalized.reserve(encoded.size() + 3U);
    for (char value : encoded) {
        if (value == '-') {
            normalized.push_back('+');
        } else if (value == '_') {
            normalized.push_back('/');
        } else if ((value >= 'A' && value <= 'Z') ||
                   (value >= 'a' && value <= 'z') ||
                   (value >= '0' && value <= '9')) {
            normalized.push_back(value);
        } else {
            error = "JWT payload contains invalid Base64URL characters";
            return false;
        }
    }
    while (normalized.size() % 4U != 0U) {
        normalized.push_back('=');
    }
    const std::size_t padding =
        !normalized.empty() && normalized.back() == '='
            ? (normalized.size() > 1U && normalized[normalized.size() - 2U] == '=' ? 2U : 1U)
            : 0U;
    decoded.resize((normalized.size() / 4U) * 3U);
    const int result = EVP_DecodeBlock(
        decoded.data(),
        reinterpret_cast<unsigned char const*>(normalized.data()),
        static_cast<int>(normalized.size())
    );
    if (result < 0 || static_cast<std::size_t>(result) < padding) {
        decoded.clear();
        error = "JWT payload could not be Base64URL-decoded";
        return false;
    }
    decoded.resize(static_cast<std::size_t>(result) - padding);
    return true;
}

[[nodiscard]] bool verifyEs384JwtWithSessionKey(
    std::string_view token,
    EVP_PKEY* sessionKey
) noexcept {
    if (sessionKey == nullptr || EVP_PKEY_get_base_id(sessionKey) != EVP_PKEY_EC ||
        EVP_PKEY_get_bits(sessionKey) != 384) {
        return false;
    }

    const auto first = token.find('.');
    const auto second = first == std::string_view::npos
        ? std::string_view::npos : token.find('.', first + 1U);
    if (first == std::string_view::npos || second == std::string_view::npos ||
        first == 0U || second == first + 1U || second + 1U >= token.size() ||
        token.find('.', second + 1U) != std::string_view::npos) {
        return false;
    }

    std::string decodeError;
    std::vector<std::uint8_t> rawSignature;
    if (!decodeBase64Url(token.substr(second + 1U), rawSignature, decodeError) ||
        rawSignature.size() != 96U) {
        OPENSSL_cleanse(rawSignature.data(), rawSignature.size());
        return false;
    }

    constexpr std::size_t CoordinateBytes = 48U;
    BIGNUM* r = BN_bin2bn(rawSignature.data(), static_cast<int>(CoordinateBytes), nullptr);
    BIGNUM* signatureS = BN_bin2bn(
        rawSignature.data() + CoordinateBytes,
        static_cast<int>(CoordinateBytes),
        nullptr
    );
    OPENSSL_cleanse(rawSignature.data(), rawSignature.size());
    if (r == nullptr || signatureS == nullptr) {
        BN_free(r);
        BN_free(signatureS);
        return false;
    }

    ECDSA_SIG* rawEcdsa = ECDSA_SIG_new();
    if (rawEcdsa == nullptr || ECDSA_SIG_set0(rawEcdsa, r, signatureS) != 1) {
        ECDSA_SIG_free(rawEcdsa);
        BN_free(r);
        BN_free(signatureS);
        return false;
    }

    const int derLength = i2d_ECDSA_SIG(rawEcdsa, nullptr);
    if (derLength <= 0 || derLength > 256) {
        ECDSA_SIG_free(rawEcdsa);
        return false;
    }
    std::vector<std::uint8_t> derSignature(static_cast<std::size_t>(derLength));
    unsigned char* derCursor = derSignature.data();
    const int written = i2d_ECDSA_SIG(rawEcdsa, &derCursor);
    ECDSA_SIG_free(rawEcdsa);
    if (written != derLength) {
        OPENSSL_cleanse(derSignature.data(), derSignature.size());
        return false;
    }

    EVP_MD_CTX* rawContext = EVP_MD_CTX_new();
    if (rawContext == nullptr) {
        OPENSSL_cleanse(derSignature.data(), derSignature.size());
        return false;
    }

    const std::string_view signingInput = token.substr(0U, second);
    const bool valid =
        EVP_DigestVerifyInit(rawContext, nullptr, EVP_sha384(), nullptr, sessionKey) == 1 &&
        EVP_DigestVerify(
            rawContext,
            derSignature.data(),
            derSignature.size(),
            reinterpret_cast<unsigned char const*>(signingInput.data()),
            signingInput.size()
        ) == 1;
    EVP_MD_CTX_free(rawContext);
    OPENSSL_cleanse(derSignature.data(), derSignature.size());
    return valid;
}

[[nodiscard]] bool isCompactJwt(std::string_view token) noexcept {
    if (token.empty() || token.size() > MaxJwtBytes) {
        return false;
    }
    const auto first = token.find('.');
    const auto second = first == std::string_view::npos
        ? std::string_view::npos
        : token.find('.', first + 1U);
    if (first == 0U || first == std::string_view::npos ||
        second == std::string_view::npos || second == first + 1U ||
        second + 1U >= token.size() ||
        token.find('.', second + 1U) != std::string_view::npos) {
        return false;
    }
    const auto validPart = [](std::string_view part) {
        return std::all_of(part.begin(), part.end(), [](char value) {
            return (value >= 'A' && value <= 'Z') ||
                (value >= 'a' && value <= 'z') ||
                (value >= '0' && value <= '9') ||
                value == '-' || value == '_';
        });
    };
    return validPart(token.substr(0U, first)) &&
        validPart(token.substr(first + 1U, second - first - 1U)) &&
        validPart(token.substr(second + 1U));
}

[[nodiscard]] bool extractJwtPayload(
    std::string_view token,
    native::json::Value& payload,
    std::string& error
) {
    if (!isCompactJwt(token)) {
        error = "ViaProxy Bedrock account contains a malformed compact JWT";
        return false;
    }
    const auto first = token.find('.');
    const auto second = token.find('.', first + 1U);
    std::vector<std::uint8_t> bytes;
    if (!decodeBase64Url(token.substr(first + 1U, second - first - 1U), bytes, error)) {
        return false;
    }
    const std::string_view json(
        reinterpret_cast<char const*>(bytes.data()), bytes.size()
    );
    const bool parsed = native::json::parse(
        json,
        payload,
        error,
        native::json::ParseLimits{
            .max_input_bytes = MaxJwtBytes,
            .max_string_bytes = MaxJwtBytes,
            .max_nodes = 8192U,
            .max_depth = 24U
        }
    );
    OPENSSL_cleanse(bytes.data(), bytes.size());
    return parsed;
}

[[nodiscard]] bool parseUuid(
    std::string_view text,
    std::array<std::uint8_t, 16>& bytes
) noexcept {
    std::array<char, 32> digits{};
    std::size_t count = 0U;
    for (char value : text) {
        if (value == '-') {
            continue;
        }
        if (count >= digits.size()) {
            return false;
        }
        const bool hex =
            (value >= '0' && value <= '9') ||
            (value >= 'a' && value <= 'f') ||
            (value >= 'A' && value <= 'F');
        if (!hex) {
            return false;
        }
        digits[count++] = value;
    }
    if (count != digits.size()) {
        return false;
    }

    const auto nibble = [](char value) -> std::uint8_t {
        if (value >= '0' && value <= '9') {
            return static_cast<std::uint8_t>(value - '0');
        }
        if (value >= 'a' && value <= 'f') {
            return static_cast<std::uint8_t>(value - 'a' + 10);
        }
        return static_cast<std::uint8_t>(value - 'A' + 10);
    };
    for (std::size_t i = 0U; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(
            (nibble(digits[i * 2U]) << 4U) | nibble(digits[i * 2U + 1U])
        );
    }
    return true;
}

[[nodiscard]] std::string uuidFromXuid(std::string_view xuid, std::string& error) {
    if (xuid.empty() || xuid.size() > 32U ||
        !std::all_of(xuid.begin(), xuid.end(), [](char value) {
            return value >= '0' && value <= '9';
        })) {
        error = "Bedrock multiplayer token contains an invalid XUID";
        return {};
    }
    const std::string source = "pocket-auth-1-xuid:" + std::string(xuid);
    std::array<unsigned char, 16> digest{};
    unsigned int digestLength = 0U;
    if (EVP_Digest(
            source.data(), source.size(), digest.data(), &digestLength,
            EVP_md5(), nullptr
        ) != 1 || digestLength != digest.size()) {
        error = "Unable to derive the saved Bedrock account UUID";
        return {};
    }
    digest[6] = static_cast<unsigned char>((digest[6] & 0x0FU) | 0x30U);
    digest[8] = static_cast<unsigned char>((digest[8] & 0x3FU) | 0x80U);

    constexpr char Hex[] = "0123456789abcdef";
    std::string uuid;
    uuid.reserve(36U);
    for (std::size_t i = 0U; i < digest.size(); ++i) {
        if (i == 4U || i == 6U || i == 8U || i == 10U) {
            uuid.push_back('-');
        }
        uuid.push_back(Hex[(digest[i] >> 4U) & 0x0FU]);
        uuid.push_back(Hex[digest[i] & 0x0FU]);
    }
    error.clear();
    return uuid;
}

[[nodiscard]] std::shared_ptr<EVP_PKEY> decodeKeyPair(
    native::json::Value const& json,
    int expectedBits,
    std::string_view expectedGroup,
    std::string_view fieldName,
    std::string& error
) {
    std::string_view algorithm;
    std::string_view publicText;
    std::string_view privateText;
    if (!getString(json, "algorithm", algorithm) || algorithm != "EC" ||
        !getString(json, "publicKey", publicText) ||
        !getString(json, "privateKey", privateText)) {
        error = std::string(fieldName) + " is not a complete EC key pair";
        return {};
    }

    std::vector<std::uint8_t> publicDer;
    std::vector<std::uint8_t> privateDer;
    if (!decodeBase64(publicText, publicDer, error) ||
        !decodeBase64(privateText, privateDer, error)) {
        OPENSSL_cleanse(privateDer.data(), privateDer.size());
        return {};
    }

    const unsigned char* publicCursor = publicDer.data();
    EVP_PKEY* publicKey = d2i_PUBKEY(
        nullptr, &publicCursor, static_cast<long>(publicDer.size())
    );
    if (publicKey == nullptr || publicCursor != publicDer.data() + publicDer.size()) {
        EVP_PKEY_free(publicKey);
        OPENSSL_cleanse(privateDer.data(), privateDer.size());
        error = std::string(fieldName) + " public key is not valid X.509 DER";
        return {};
    }

    const unsigned char* privateCursor = privateDer.data();
    PKCS8_PRIV_KEY_INFO* privateInfo = d2i_PKCS8_PRIV_KEY_INFO(
        nullptr, &privateCursor, static_cast<long>(privateDer.size())
    );
    EVP_PKEY* privateKey = nullptr;
    if (privateInfo != nullptr && privateCursor == privateDer.data() + privateDer.size()) {
        privateKey = EVP_PKCS82PKEY(privateInfo);
    }
    PKCS8_PRIV_KEY_INFO_free(privateInfo);
    OPENSSL_cleanse(privateDer.data(), privateDer.size());

    const auto curveNidForName = [](std::string_view name) noexcept -> int {
        if (name == "secp384r1") return NID_secp384r1;
        if (name == "prime256v1") return NID_X9_62_prime256v1;
        return NID_undef;
    };
    const auto expectedCurveNid = curveNidForName(expectedGroup);
    const EC_KEY* publicEcKey = EVP_PKEY_get0_EC_KEY(publicKey);
    const EC_KEY* privateEcKey = privateKey == nullptr
        ? nullptr : EVP_PKEY_get0_EC_KEY(privateKey);
    const EC_GROUP* publicGroup = publicEcKey == nullptr
        ? nullptr : EC_KEY_get0_group(publicEcKey);
    const EC_GROUP* privateGroup = privateEcKey == nullptr
        ? nullptr : EC_KEY_get0_group(privateEcKey);
    const bool validGroup =
        expectedCurveNid != NID_undef &&
        publicGroup != nullptr && privateGroup != nullptr &&
        EC_GROUP_get_curve_name(publicGroup) == expectedCurveNid &&
        EC_GROUP_get_curve_name(privateGroup) == expectedCurveNid;

    const bool validPair =
        privateKey != nullptr &&
        EVP_PKEY_get_base_id(publicKey) == EVP_PKEY_EC &&
        EVP_PKEY_get_base_id(privateKey) == EVP_PKEY_EC &&
        EVP_PKEY_get_bits(publicKey) == expectedBits &&
        EVP_PKEY_get_bits(privateKey) == expectedBits &&
        validGroup &&
        EVP_PKEY_cmp(publicKey, privateKey) == 1;

    EVP_PKEY_free(publicKey);
    if (!validPair) {
        EVP_PKEY_free(privateKey);
        error = std::string(fieldName) + " keys do not match or use the expected EC curve";
        return {};
    }
    return std::shared_ptr<EVP_PKEY>(privateKey, [](EVP_PKEY* key) {
        EVP_PKEY_free(key);
    });
}

} // namespace

bool parseViaProxyBedrockAccount(
    native::json::Value const& json,
    std::size_t accountIndex,
    ViaProxyBedrockAccount& account,
    std::string& error
) {
    std::string_view deviceIdText;
    std::string_view deviceType;
    if (!getString(json, "deviceId", deviceIdText) ||
        !getString(json, "deviceType", deviceType)) {
        error = "Bedrock account is missing its device identity fields";
        return false;
    }
    std::array<std::uint8_t, 16> parsedDeviceId{};
    if (!parseUuid(deviceIdText, parsedDeviceId)) {
        error = "Bedrock account has an invalid deviceId";
        return false;
    }

    account.account_index = accountIndex;
    account.device_type.assign(deviceType);
    account.device_id.assign(deviceIdText);

    const auto* sessionKeyPair = json.find("sessionKeyPair");
    if (sessionKeyPair == nullptr) {
        error = "Bedrock account is missing its sessionKeyPair";
        return false;
    }
    account.session_key_pair = decodeKeyPair(
        *sessionKeyPair, 384, "secp384r1", "sessionKeyPair", error
    );
    if (!account.session_key_pair) {
        return false;
    }

    const auto* deviceKeyPair = json.find("deviceKeyPair");
    if (deviceKeyPair != nullptr) {
        account.device_key_pair = decodeKeyPair(
            *deviceKeyPair, 256, "prime256v1", "deviceKeyPair", error
        );
        if (!account.device_key_pair) {
            return false;
        }
    }

    const auto* multiplayer = json.find("minecraftMultiplayerToken");
    if (multiplayer == nullptr ||
        !getInt64(*multiplayer, "expireTimeMs", account.multiplayer_token_expire_time_ms)) {
        error = "Bedrock account is missing multiplayer token expiry metadata";
        return false;
    }
    std::string_view multiplayerToken;
    if (!getString(*multiplayer, "token", multiplayerToken) ||
        !isCompactJwt(multiplayerToken)) {
        error = "Bedrock account contains a malformed multiplayer JWT";
        return false;
    }

    native::json::Value tokenPayload;
    JsonWiper tokenPayloadWiper(tokenPayload);
    if (!extractJwtPayload(multiplayerToken, tokenPayload, error)) {
        return false;
    }
    std::string_view displayName;
    std::string_view xuid;
    if (!getString(tokenPayload, "xname", displayName) ||
        !getString(tokenPayload, "xid", xuid) || displayName.empty()) {
        error = "Bedrock multiplayer JWT does not contain xname and xid claims";
        return false;
    }
    account.display_name.assign(displayName);
    account.xuid.assign(xuid);
    account.bedrock_uuid = uuidFromXuid(xuid, error);
    if (account.bedrock_uuid.empty()) {
        return false;
    }
    account.mMultiplayerToken.assign(multiplayerToken);

    const auto* certificateChain = json.find("minecraftCertificateChain");
    if (certificateChain == nullptr) {
        error = "Bedrock account is missing its certificate chain";
        return false;
    }
    std::string_view mojangJwt;
    std::string_view identityJwt;
    if (!getString(*certificateChain, "mojangJwt", mojangJwt) ||
        !getString(*certificateChain, "identityJwt", identityJwt) ||
        !isCompactJwt(mojangJwt) || !isCompactJwt(identityJwt)) {
        error = "Bedrock account certificate chain is incomplete or malformed";
        return false;
    }
    account.mMojangJwt.assign(mojangJwt);
    account.mIdentityJwt.assign(identityJwt);

    const auto* msaConfig = json.find("msaApplicationConfig");
    if (msaConfig != nullptr) {
        std::string_view clientId;
        std::string_view scope;
        if (!getString(*msaConfig, "clientId", clientId) ||
            !getString(*msaConfig, "scope", scope)) {
            error = "Bedrock account has an invalid MSA application configuration";
            return false;
        }
        account.msa_client_id.assign(clientId);
        account.msa_scope.assign(scope);
    }

    const auto* msaToken = json.find("msaToken");
    if (msaToken != nullptr) {
        (void)getInt64(*msaToken, "expireTimeMs", account.msa_token_expire_time_ms);
        std::string_view refreshToken;
        if (getString(*msaToken, "refreshToken", refreshToken)) {
            account.mMsaRefreshToken.assign(refreshToken);
        }
        std::string_view accessToken;
        if (getString(*msaToken, "accessToken", accessToken)) {
            account.mMsaAccessToken.assign(accessToken);
        }
    }
    OPENSSL_cleanse(parsedDeviceId.data(), parsedDeviceId.size());
    error.clear();
    return true;
}

SecureString::SecureString(std::string_view value) { assign(value); }
SecureString::~SecureString() { clear(); }

SecureString::SecureString(SecureString&& other) noexcept
    : mBytes(std::move(other.mBytes)) {
    other.mBytes.clear();
}

SecureString& SecureString::operator=(SecureString&& other) noexcept {
    if (this != &other) {
        clear();
        mBytes = std::move(other.mBytes);
        other.mBytes.clear();
    }
    return *this;
}

void SecureString::assign(std::string_view value) {
    clear();
    mBytes.assign(value.begin(), value.end());
}

void SecureString::clear() noexcept {
    if (!mBytes.empty()) {
        OPENSSL_cleanse(mBytes.data(), mBytes.size());
        mBytes.clear();
    }
}

bool SecureString::empty() const noexcept { return mBytes.empty(); }

std::string_view SecureString::view() const noexcept {
    return mBytes.empty() ? std::string_view{} :
        std::string_view(mBytes.data(), mBytes.size());
}

std::string_view ViaProxyBedrockAccount::multiplayerToken() const noexcept {
    return mMultiplayerToken.view();
}
std::string_view ViaProxyBedrockAccount::mojangJwt() const noexcept {
    return mMojangJwt.view();
}
std::string_view ViaProxyBedrockAccount::identityJwt() const noexcept {
    return mIdentityJwt.view();
}
std::string_view ViaProxyBedrockAccount::msaRefreshToken() const noexcept {
    return mMsaRefreshToken.view();
}
std::string_view ViaProxyBedrockAccount::msaAccessToken() const noexcept {
    return mMsaAccessToken.view();
}
bool ViaProxyBedrockAccount::hasRefreshToken() const noexcept {
    return !mMsaRefreshToken.empty();
}
bool ViaProxyBedrockAccount::hasDeviceSigningKey() const noexcept {
    return static_cast<bool>(device_key_pair);
}
bool ViaProxyBedrockAccount::multiplayerTokenUsable(
    std::int64_t now_unix_ms
) const noexcept {
    return !mMultiplayerToken.empty() &&
        multiplayer_token_expire_time_ms > now_unix_ms;
}

std::optional<BedrockLoginMaterial> ViaProxyBedrockAccount::makeLoginMaterial(
    std::string skin_jwt,
    std::int64_t now_unix_ms,
    std::string& error
) const {
    if (!multiplayerTokenUsable(now_unix_ms)) {
        error = "Saved Bedrock multiplayer token is expired; refresh the existing MSA account first";
        return std::nullopt;
    }
    if (!isCompactJwt(skin_jwt)) {
        error = "Generated Bedrock skin JWT is malformed";
        return std::nullopt;
    }
    BedrockLoginMaterial material;
    // ViaBedrock chooses SelfSigned when the saved multiplayer JWT verifies
    // against this account's P-384 session key. Otherwise it uses Full auth.
    material.authentication_type = verifyEs384JwtWithSessionKey(
        multiplayerToken(), session_key_pair.get()
    ) ? BedrockAuthenticationType::self_signed : BedrockAuthenticationType::full;
    material.multiplayer_token.assign(multiplayerToken());
    material.skin_jwt = std::move(skin_jwt);
    material.multiplayer_token_expires_at_unix_ms = multiplayer_token_expire_time_ms;
    error.clear();
    return material;
}

bool ViaProxyBedrockAccountStore::loadFromJson(
    std::string_view json,
    std::string& error
) {
    native::json::Value root;
    JsonWiper rootWiper(root);
    if (!native::json::parse(json, root, error)) {
        return false;
    }
    const auto* accounts = root.find("accountsV4");
    if (accounts == nullptr || accounts->type != native::json::Value::Type::array) {
        error = "ViaProxy saves.json does not contain an accountsV4 array";
        return false;
    }
    if (accounts->array.size() > MaxAccountCount) {
        error = "ViaProxy account list exceeds the configured account-count limit";
        return false;
    }

    std::vector<ViaProxyBedrockAccount> parsedAccounts;
    for (std::size_t index = 0U; index < accounts->array.size(); ++index) {
        const auto& item = accounts->array[index];
        if (item.type != native::json::Value::Type::object) {
            error = "ViaProxy accountsV4 contains a non-object account record";
            return false;
        }
        std::string_view accountType;
        if (!getString(item, "accountType", accountType)) {
            error = "ViaProxy account record is missing accountType";
            return false;
        }
        if (accountType != BedrockAccountType) {
            continue;
        }

        ViaProxyBedrockAccount account;
        if (!parseViaProxyBedrockAccount(item, index, account, error)) {
            error = "Invalid ViaProxy Bedrock account at saved index " +
                std::to_string(index) + ": " + error;
            return false;
        }
        parsedAccounts.emplace_back(std::move(account));
    }

    mAccounts = std::move(parsedAccounts);
    error.clear();
    return true;
}

bool ViaProxyBedrockAccountStore::loadFromFile(
    std::string const& path,
    std::string& error
) {
    std::error_code filesystemError;
    const auto size = std::filesystem::file_size(path, filesystemError);
    if (filesystemError || size == 0U ||
        size > static_cast<std::uintmax_t>(MaxSavesBytes)) {
        error = "ViaProxy saves.json is missing, empty, unreadable, or exceeds 16 MiB";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "Unable to open ViaProxy saves.json";
        return false;
    }
    std::string contents(static_cast<std::size_t>(size), '\0');
    input.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!input || static_cast<std::size_t>(input.gcount()) != contents.size()) {
        error = "Unable to read the complete ViaProxy saves.json file";
        OPENSSL_cleanse(contents.data(), contents.size());
        return false;
    }
    const bool loaded = loadFromJson(contents, error);
    OPENSSL_cleanse(contents.data(), contents.size());
    return loaded;
}

std::vector<ViaProxyBedrockAccount> const&
ViaProxyBedrockAccountStore::accounts() const noexcept {
    return mAccounts;
}

ViaProxyBedrockAccount const* ViaProxyBedrockAccountStore::findBySavedIndex(
    std::size_t account_index
) const noexcept {
    const auto found = std::find_if(
        mAccounts.begin(), mAccounts.end(),
        [account_index](ViaProxyBedrockAccount const& account) {
            return account.account_index == account_index;
        }
    );
    return found == mAccounts.end() ? nullptr : &*found;
}

ViaProxyBedrockAccount const* ViaProxyBedrockAccountStore::findByBedrockUuid(
    std::string_view uuid
) const noexcept {
    const auto found = std::find_if(
        mAccounts.begin(), mAccounts.end(),
        [uuid](ViaProxyBedrockAccount const& account) {
            return account.bedrock_uuid == uuid;
        }
    );
    return found == mAccounts.end() ? nullptr : &*found;
}

} // namespace native::auth
