#pragma once

#include "native/auth/bedrock_login_packet.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <openssl/evp.h>

namespace native::json { struct Value; }

namespace native::auth {

// Move-only secret storage; backing bytes are cleansed before release.
class SecureString final {
public:
    SecureString() = default;
    explicit SecureString(std::string_view value);
    ~SecureString();
    SecureString(SecureString const&) = delete;
    SecureString& operator=(SecureString const&) = delete;
    SecureString(SecureString&& other) noexcept;
    SecureString& operator=(SecureString&& other) noexcept;
    void assign(std::string_view value);
    void clear() noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] std::string_view view() const noexcept;
private:
    std::vector<char> mBytes;
};

// One BedrockAccount record from ViaProxy saves.json/accountsV4. account_index
// is the original JSON array position, so existing external mapping records
// can keep referring to the same saved account.
class ViaProxyBedrockAccount final {
public:
    ViaProxyBedrockAccount() = default;
    ~ViaProxyBedrockAccount() = default;
    ViaProxyBedrockAccount(ViaProxyBedrockAccount const&) = delete;
    ViaProxyBedrockAccount& operator=(ViaProxyBedrockAccount const&) = delete;
    ViaProxyBedrockAccount(ViaProxyBedrockAccount&&) noexcept = default;
    ViaProxyBedrockAccount& operator=(ViaProxyBedrockAccount&&) noexcept = default;

    std::size_t account_index{0U};
    std::string display_name;
    std::string xuid;
    std::string bedrock_uuid;
    std::string device_id;
    std::string device_type;
    std::string msa_client_id;
    std::string msa_scope;
    std::int64_t multiplayer_token_expire_time_ms{0};
    std::int64_t msa_token_expire_time_ms{0};
    std::shared_ptr<EVP_PKEY> session_key_pair;
    std::shared_ptr<EVP_PKEY> device_key_pair;

    [[nodiscard]] std::string_view multiplayerToken() const noexcept;
    [[nodiscard]] std::string_view mojangJwt() const noexcept;
    [[nodiscard]] std::string_view identityJwt() const noexcept;
    [[nodiscard]] std::string_view msaRefreshToken() const noexcept;
    [[nodiscard]] std::string_view msaAccessToken() const noexcept;
    [[nodiscard]] bool hasRefreshToken() const noexcept;
    [[nodiscard]] bool hasDeviceSigningKey() const noexcept;
    [[nodiscard]] bool multiplayerTokenUsable(std::int64_t now_unix_ms) const noexcept;

    [[nodiscard]] std::optional<BedrockLoginMaterial> makeLoginMaterial(
        std::string skin_jwt,
        std::int64_t now_unix_ms,
        std::string& error
    ) const;

private:
    friend class ViaProxyBedrockAccountStore;
    friend bool parseViaProxyBedrockAccount(
        native::json::Value const&,
        std::size_t,
        ViaProxyBedrockAccount&,
        std::string&
    );
    SecureString mMultiplayerToken;
    SecureString mMojangJwt;
    SecureString mIdentityJwt;
    SecureString mMsaRefreshToken;
    SecureString mMsaAccessToken;
};

// Read-only importer for ViaProxy's saves.json accountsV4 collection. It only
// selects the exact BedrockAccount class, validates structure/keypair/token
// metadata, and never rewrites the source file or logs credential contents.
class ViaProxyBedrockAccountStore final {
public:
    static constexpr std::string_view BedrockAccountType =
        "net.raphimc.viaproxy.saves.impl.accounts.BedrockAccount";

    [[nodiscard]] bool loadFromJson(std::string_view json, std::string& error);
    [[nodiscard]] bool loadFromFile(std::string const& path, std::string& error);
    [[nodiscard]] std::vector<ViaProxyBedrockAccount> const& accounts() const noexcept;
    [[nodiscard]] ViaProxyBedrockAccount const* findBySavedIndex(
        std::size_t account_index
    ) const noexcept;
    [[nodiscard]] ViaProxyBedrockAccount const* findByBedrockUuid(
        std::string_view uuid
    ) const noexcept;

private:
    std::vector<ViaProxyBedrockAccount> mAccounts;
};

} // namespace native::auth
