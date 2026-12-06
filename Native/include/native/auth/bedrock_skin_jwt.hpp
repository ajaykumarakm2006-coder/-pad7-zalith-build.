#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <openssl/evp.h>

namespace native::auth {

struct BedrockSkinJwtInput {
    std::string third_party_name;
    std::string server_address;
    std::string device_id;
    std::string self_signed_id;
    std::string device_model{"Native C++ Gateway"};
    std::string device_type{"Windows10"};
    std::string game_version{"1.26.60"};
    std::string geometry_identifier{"geometry.humanoid.custom"};
    std::string geometry_json;
    std::vector<std::uint8_t> skin_rgba;
    std::uint32_t skin_width{64U};
    std::uint32_t skin_height{64U};
    // -1 derives the BuildPlatform from device_type.
    std::int32_t build_platform{-1};
    std::int32_t input_mode{1};
    std::int32_t graphics_mode{1};
    std::int32_t gui_scale{-1};
    std::int32_t ui_profile{0};
    std::int32_t memory_tier{4};
    std::int32_t max_view_distance{96};
};

[[nodiscard]] bool buildBedrockSkinJwt(
    EVP_PKEY* session_key_pair,
    BedrockSkinJwtInput const& input,
    std::string& jwt,
    std::string& error
);

[[nodiscard]] std::int64_t bedrockClientRandomId(
    std::string_view self_signed_id
) noexcept;

} // namespace native::auth
