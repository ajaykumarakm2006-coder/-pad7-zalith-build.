#include "native/json/value.hpp"

#include <algorithm>
#include <openssl/crypto.h>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace native::json {
namespace {

[[nodiscard]] bool isUtf8(std::string_view value) noexcept {
    std::size_t offset = 0U;
    while (offset < value.size()) {
        const auto first = static_cast<unsigned char>(value[offset]);
        if (first <= 0x7FU) {
            ++offset;
            continue;
        }

        std::uint32_t codepoint = 0U;
        std::size_t continuationCount = 0U;
        if (first >= 0xC2U && first <= 0xDFU) {
            codepoint = static_cast<std::uint32_t>(first & 0x1FU);
            continuationCount = 1U;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            codepoint = static_cast<std::uint32_t>(first & 0x0FU);
            continuationCount = 2U;
        } else if (first >= 0xF0U && first <= 0xF4U) {
            codepoint = static_cast<std::uint32_t>(first & 0x07U);
            continuationCount = 3U;
        } else {
            return false;
        }

        if (continuationCount > value.size() - offset - 1U) {
            return false;
        }
        for (std::size_t i = 1U; i <= continuationCount; ++i) {
            const auto next = static_cast<unsigned char>(value[offset + i]);
            if ((next & 0xC0U) != 0x80U) {
                return false;
            }
            codepoint = (codepoint << 6U) | static_cast<std::uint32_t>(next & 0x3FU);
        }
        if ((continuationCount == 1U && codepoint < 0x80U) ||
            (continuationCount == 2U && codepoint < 0x800U) ||
            (continuationCount == 3U && codepoint < 0x10000U) ||
            (codepoint >= 0xD800U && codepoint <= 0xDFFFU) ||
            codepoint > 0x10FFFFU) {
            return false;
        }
        offset += continuationCount + 1U;
    }
    return true;
}

void appendUtf8(std::string& output, std::uint32_t codepoint) {
    if (codepoint <= 0x7FU) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FFU) {
        output.push_back(static_cast<char>(0xC0U | (codepoint >> 6U)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else if (codepoint <= 0xFFFFU) {
        output.push_back(static_cast<char>(0xE0U | (codepoint >> 12U)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else {
        output.push_back(static_cast<char>(0xF0U | (codepoint >> 18U)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
}

class Parser final {
public:
    Parser(std::string_view input, ParseLimits limits)
        : mInput(input), mLimits(limits) {}

    [[nodiscard]] bool run(Value& output, std::string& error) {
        if (mInput.empty() || mInput.size() > mLimits.max_input_bytes) {
            error = "JSON input is empty or exceeds its configured size limit";
            return false;
        }
        Value parsed;
        skipWhitespace();
        if (!parseValue(0U, parsed)) {
            cleanse(parsed);
            error = mError.empty() ? "JSON document is malformed" : mError;
            return false;
        }
        skipWhitespace();
        if (mOffset != mInput.size()) {
            cleanse(parsed);
            error = "JSON document contains trailing data";
            return false;
        }
        cleanse(output);
        output = std::move(parsed);
        error.clear();
        return true;
    }

private:
    void fail(std::string message) {
        if (mError.empty()) {
            mError = std::move(message);
        }
    }

    void skipWhitespace() noexcept {
        while (mOffset < mInput.size()) {
            const char value = mInput[mOffset];
            if (value == ' ' || value == '\t' || value == '\r' || value == '\n') {
                ++mOffset;
            } else {
                break;
            }
        }
    }

    [[nodiscard]] bool consume(char expected) noexcept {
        if (mOffset >= mInput.size() || mInput[mOffset] != expected) {
            return false;
        }
        ++mOffset;
        return true;
    }

    [[nodiscard]] bool parseHex4(std::uint32_t& output) {
        if (mInput.size() - mOffset < 4U) {
            fail("JSON Unicode escape is truncated");
            return false;
        }
        output = 0U;
        for (unsigned int i = 0U; i < 4U; ++i) {
            const char digit = mInput[mOffset++];
            output <<= 4U;
            if (digit >= '0' && digit <= '9') {
                output |= static_cast<std::uint32_t>(digit - '0');
            } else if (digit >= 'a' && digit <= 'f') {
                output |= static_cast<std::uint32_t>(digit - 'a' + 10);
            } else if (digit >= 'A' && digit <= 'F') {
                output |= static_cast<std::uint32_t>(digit - 'A' + 10);
            } else {
                fail("JSON Unicode escape contains a non-hexadecimal digit");
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool parseString(std::string& output) {
        if (!consume('"')) {
            fail("JSON string was expected");
            return false;
        }
        output.clear();
        while (mOffset < mInput.size()) {
            const auto value = static_cast<unsigned char>(mInput[mOffset++]);
            if (value == static_cast<unsigned char>('"')) {
                if (output.size() > mLimits.max_string_bytes || !isUtf8(output)) {
                    fail("JSON string is oversized or is not valid UTF-8");
                    return false;
                }
                return true;
            }
            if (value < 0x20U) {
                fail("JSON string contains an unescaped control character");
                return false;
            }
            if (value != static_cast<unsigned char>('\\')) {
                output.push_back(static_cast<char>(value));
                if (output.size() > mLimits.max_string_bytes) {
                    fail("JSON string exceeds its configured size limit");
                    return false;
                }
                continue;
            }
            if (mOffset >= mInput.size()) {
                fail("JSON escape is truncated");
                return false;
            }

            const char escaped = mInput[mOffset++];
            switch (escaped) {
            case '"': output.push_back('"'); break;
            case '\\': output.push_back('\\'); break;
            case '/': output.push_back('/'); break;
            case 'b': output.push_back('\b'); break;
            case 'f': output.push_back('\f'); break;
            case 'n': output.push_back('\n'); break;
            case 'r': output.push_back('\r'); break;
            case 't': output.push_back('\t'); break;
            case 'u': {
                std::uint32_t codepoint = 0U;
                if (!parseHex4(codepoint)) {
                    return false;
                }
                if (codepoint >= 0xD800U && codepoint <= 0xDBFFU) {
                    if (mInput.size() - mOffset < 6U ||
                        mInput[mOffset] != '\\' || mInput[mOffset + 1U] != 'u') {
                        fail("JSON high surrogate is missing its low surrogate");
                        return false;
                    }
                    mOffset += 2U;
                    std::uint32_t low = 0U;
                    if (!parseHex4(low) || low < 0xDC00U || low > 0xDFFFU) {
                        fail("JSON surrogate pair is invalid");
                        return false;
                    }
                    codepoint = 0x10000U +
                        ((codepoint - 0xD800U) << 10U) + (low - 0xDC00U);
                } else if (codepoint >= 0xDC00U && codepoint <= 0xDFFFU) {
                    fail("JSON contains an unpaired low surrogate");
                    return false;
                }
                appendUtf8(output, codepoint);
                break;
            }
            default:
                fail("JSON string contains an invalid escape");
                return false;
            }
            if (output.size() > mLimits.max_string_bytes) {
                fail("JSON string exceeds its configured size limit");
                return false;
            }
        }
        fail("JSON string is unterminated");
        return false;
    }

    [[nodiscard]] bool parseNumber(Value& output) {
        const std::size_t start = mOffset;
        (void)consume('-');

        if (consume('0')) {
            if (mOffset < mInput.size() &&
                mInput[mOffset] >= '0' && mInput[mOffset] <= '9') {
                fail("JSON number contains a leading zero");
                return false;
            }
        } else {
            if (mOffset >= mInput.size() ||
                mInput[mOffset] < '1' || mInput[mOffset] > '9') {
                fail("JSON number has no integer digits");
                return false;
            }
            while (mOffset < mInput.size() &&
                   mInput[mOffset] >= '0' && mInput[mOffset] <= '9') {
                ++mOffset;
            }
        }

        if (consume('.')) {
            const std::size_t fractionStart = mOffset;
            while (mOffset < mInput.size() &&
                   mInput[mOffset] >= '0' && mInput[mOffset] <= '9') {
                ++mOffset;
            }
            if (mOffset == fractionStart) {
                fail("JSON fraction has no digits");
                return false;
            }
        }

        if (mOffset < mInput.size() &&
            (mInput[mOffset] == 'e' || mInput[mOffset] == 'E')) {
            ++mOffset;
            if (mOffset < mInput.size() &&
                (mInput[mOffset] == '+' || mInput[mOffset] == '-')) {
                ++mOffset;
            }
            const std::size_t exponentStart = mOffset;
            while (mOffset < mInput.size() &&
                   mInput[mOffset] >= '0' && mInput[mOffset] <= '9') {
                ++mOffset;
            }
            if (mOffset == exponentStart) {
                fail("JSON exponent has no digits");
                return false;
            }
        }

        output.type = Value::Type::number;
        output.scalar.assign(mInput.substr(start, mOffset - start));
        return true;
    }

    [[nodiscard]] bool parseLiteral(std::string_view literal) {
        if (mInput.substr(mOffset, literal.size()) != literal) {
            fail("JSON literal is malformed");
            return false;
        }
        mOffset += literal.size();
        return true;
    }

    [[nodiscard]] bool parseValue(std::size_t depth, Value& output) {
        if (depth > mLimits.max_depth) {
            fail("JSON nesting exceeds its configured depth limit");
            return false;
        }
        if (++mNodes > mLimits.max_nodes) {
            fail("JSON document contains too many values");
            return false;
        }
        skipWhitespace();
        if (mOffset >= mInput.size()) {
            fail("JSON value is missing");
            return false;
        }

        const char token = mInput[mOffset];
        if (token == '"') {
            output.type = Value::Type::string;
            return parseString(output.scalar);
        }
        if (token == '{') {
            ++mOffset;
            output.type = Value::Type::object;
            skipWhitespace();
            if (consume('}')) {
                return true;
            }
            for (;;) {
                skipWhitespace();
                std::string key;
                if (!parseString(key)) {
                    return false;
                }
                if (std::any_of(output.object.begin(), output.object.end(),
                    [&key](auto const& item) { return item.first == key; })) {
                    fail("JSON object contains a duplicate key");
                    return false;
                }
                skipWhitespace();
                if (!consume(':')) {
                    fail("JSON object key is missing a colon");
                    return false;
                }
                Value child;
                if (!parseValue(depth + 1U, child)) {
                    return false;
                }
                output.object.emplace_back(std::move(key), std::move(child));
                skipWhitespace();
                if (consume('}')) {
                    return true;
                }
                if (!consume(',')) {
                    fail("JSON object is missing a comma or closing brace");
                    return false;
                }
            }
        }
        if (token == '[') {
            ++mOffset;
            output.type = Value::Type::array;
            skipWhitespace();
            if (consume(']')) {
                return true;
            }
            for (;;) {
                Value child;
                if (!parseValue(depth + 1U, child)) {
                    return false;
                }
                output.array.emplace_back(std::move(child));
                skipWhitespace();
                if (consume(']')) {
                    return true;
                }
                if (!consume(',')) {
                    fail("JSON array is missing a comma or closing bracket");
                    return false;
                }
            }
        }
        if (token == 't') {
            if (!parseLiteral("true")) {
                return false;
            }
            output.type = Value::Type::boolean;
            output.boolean_value = true;
            return true;
        }
        if (token == 'f') {
            if (!parseLiteral("false")) {
                return false;
            }
            output.type = Value::Type::boolean;
            output.boolean_value = false;
            return true;
        }
        if (token == 'n') {
            if (!parseLiteral("null")) {
                return false;
            }
            output.type = Value::Type::null_value;
            return true;
        }
        if (token == '-' || (token >= '0' && token <= '9')) {
            return parseNumber(output);
        }
        fail("JSON value begins with an invalid token");
        return false;
    }

    std::string_view mInput;
    ParseLimits mLimits;
    std::size_t mOffset{0U};
    std::size_t mNodes{0U};
    std::string mError;
};

} // namespace

void cleanse(Value& value) noexcept {
    if (!value.scalar.empty()) {
        OPENSSL_cleanse(value.scalar.data(), value.scalar.size());
        value.scalar.clear();
    }
    for (auto& entry : value.object) {
        if (!entry.first.empty()) {
            OPENSSL_cleanse(entry.first.data(), entry.first.size());
            entry.first.clear();
        }
        cleanse(entry.second);
    }
    for (auto& item : value.array) {
        cleanse(item);
    }
    value.object.clear();
    value.array.clear();
    value.boolean_value = false;
    value.type = Value::Type::null_value;
}

Value const* Value::find(std::string_view key) const noexcept {
    if (type != Type::object) {
        return nullptr;
    }
    for (auto const& entry : object) {
        if (entry.first == key) {
            return &entry.second;
        }
    }
    return nullptr;
}

bool Value::asString(std::string_view& output) const noexcept {
    if (type != Type::string) {
        return false;
    }
    output = scalar;
    return true;
}

bool Value::asInt64(std::int64_t& output) const noexcept {
    if (type != Type::number || scalar.empty()) {
        return false;
    }
    const auto result = std::from_chars(
        scalar.data(), scalar.data() + scalar.size(), output
    );
    return result.ec == std::errc{} && result.ptr == scalar.data() + scalar.size();
}

bool Value::asBool(bool& output) const noexcept {
    if (type != Type::boolean) {
        return false;
    }
    output = boolean_value;
    return true;
}

bool parse(
    std::string_view input,
    Value& output,
    std::string& error,
    ParseLimits limits
) {
    Parser parser(input, limits);
    Value parsed;
    if (!parser.run(parsed, error)) {
        return false;
    }
    output = std::move(parsed);
    return true;
}

} // namespace native::json
