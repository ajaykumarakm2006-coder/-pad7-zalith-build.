#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace native::json {

struct Value {
    enum class Type {
        null_value,
        boolean,
        number,
        string,
        array,
        object,
    };

    Type type{Type::null_value};
    bool boolean_value{false};
    // For number values the source token is retained so integers are parsed
    // without floating-point rounding.
    std::string scalar;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    [[nodiscard]] Value const* find(std::string_view key) const noexcept;
    [[nodiscard]] bool asString(std::string_view& output) const noexcept;
    [[nodiscard]] bool asInt64(std::int64_t& output) const noexcept;
    [[nodiscard]] bool asBool(bool& output) const noexcept;
};

struct ParseLimits {
    std::size_t max_input_bytes{16U * 1024U * 1024U};
    std::size_t max_string_bytes{2U * 1024U * 1024U};
    std::size_t max_nodes{250'000U};
    std::size_t max_depth{32U};
};

void cleanse(Value& value) noexcept;

[[nodiscard]] bool parse(
    std::string_view input,
    Value& output,
    std::string& error,
    ParseLimits limits = {}
);

} // namespace native::json
