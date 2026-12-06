#include "native/auth/java_has_joined_verifier.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <utility>

namespace native::auth {
namespace {

constexpr std::size_t MaxResponseBytes = 1024U * 1024U;
constexpr std::size_t MaxJsonDepth = 32U;
constexpr std::string_view SessionServerEndpoint =
    "https://sessionserver.mojang.com/session/minecraft/hasJoined";

[[nodiscard]] bool isHex(char value) noexcept {
    return (value >= '0' && value <= '9') ||
        (value >= 'a' && value <= 'f') ||
        (value >= 'A' && value <= 'F');
}

[[nodiscard]] char lowerAscii(char value) noexcept {
    if (value >= 'A' && value <= 'Z') {
        return static_cast<char>(value - 'A' + 'a');
    }
    return value;
}

[[nodiscard]] bool equalAsciiInsensitive(
    std::string_view left,
    std::string_view right
) noexcept {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t i = 0U; i < left.size(); ++i) {
        if (lowerAscii(left[i]) != lowerAscii(right[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validUsername(std::string_view username) noexcept {
    if (username.empty() || username.size() > 16U) {
        return false;
    }
    for (char value : username) {
        if (!((value >= 'A' && value <= 'Z') ||
              (value >= 'a' && value <= 'z') ||
              (value >= '0' && value <= '9') ||
              value == '_')) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validServerHash(std::string_view hash) noexcept {
    if (hash.empty() || hash.size() > 41U) {
        return false;
    }
    std::size_t first = 0U;
    if (hash.front() == '-') {
        first = 1U;
        if (hash.size() == 1U) {
            return false;
        }
    }
    if (hash[first] == '0' && hash.size() - first > 1U) {
        return false;
    }
    for (std::size_t i = first; i < hash.size(); ++i) {
        if (!isHex(hash[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string percentEncode(std::string_view value) {
    constexpr char Hex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size());
    for (char rawByte : value) {
        const auto byte = static_cast<unsigned char>(rawByte);
        const bool unreserved =
            (byte >= 'A' && byte <= 'Z') ||
            (byte >= 'a' && byte <= 'z') ||
            (byte >= '0' && byte <= '9') ||
            byte == '-' || byte == '_' || byte == '.' || byte == '~';
        if (unreserved) {
            encoded.push_back(static_cast<char>(byte));
        } else {
            encoded.push_back('%');
            encoded.push_back(Hex[(byte >> 4U) & 0x0FU]);
            encoded.push_back(Hex[byte & 0x0FU]);
        }
    }
    return encoded;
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

class JsonReader final {
public:
    explicit JsonReader(std::string_view input) : mInput(input) {}

    [[nodiscard]] bool parseProfile(
        std::string& uuid,
        std::string& name
    ) {
        skipWhitespace();
        if (!consume('{')) {
            return false;
        }

        bool haveUuid = false;
        bool haveName = false;
        skipWhitespace();
        if (consume('}')) {
            skipWhitespace();
            return mOffset == mInput.size();
        }

        while (mOffset < mInput.size()) {
            std::string key;
            if (!parseString(key)) {
                return false;
            }
            skipWhitespace();
            if (!consume(':')) {
                return false;
            }
            skipWhitespace();

            if (key == "id") {
                if (haveUuid || !parseString(uuid)) {
                    return false;
                }
                haveUuid = true;
            } else if (key == "name") {
                if (haveName || !parseString(name)) {
                    return false;
                }
                haveName = true;
            } else if (!skipValue(1U)) {
                return false;
            }

            skipWhitespace();
            if (consume('}')) {
                skipWhitespace();
                return mOffset == mInput.size() && haveUuid && haveName;
            }
            if (!consume(',')) {
                return false;
            }
            skipWhitespace();
        }
        return false;
    }

private:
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

    [[nodiscard]] bool parseHex4(std::uint32_t& value) noexcept {
        if (mInput.size() - mOffset < 4U) {
            return false;
        }
        value = 0U;
        for (unsigned int i = 0U; i < 4U; ++i) {
            const char digit = mInput[mOffset++];
            value <<= 4U;
            if (digit >= '0' && digit <= '9') {
                value |= static_cast<std::uint32_t>(digit - '0');
            } else if (digit >= 'a' && digit <= 'f') {
                value |= static_cast<std::uint32_t>(digit - 'a' + 10);
            } else if (digit >= 'A' && digit <= 'F') {
                value |= static_cast<std::uint32_t>(digit - 'A' + 10);
            } else {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool parseString(std::string& output) {
        if (!consume('"')) {
            return false;
        }
        output.clear();
        while (mOffset < mInput.size()) {
            const unsigned char value = static_cast<unsigned char>(mInput[mOffset++]);
            if (value == static_cast<unsigned char>('"')) {
                return true;
            }
            if (value < 0x20U) {
                return false;
            }
            if (value != static_cast<unsigned char>('\\')) {
                output.push_back(static_cast<char>(value));
                continue;
            }
            if (mOffset >= mInput.size()) {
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
                        return false;
                    }
                    mOffset += 2U;
                    std::uint32_t low = 0U;
                    if (!parseHex4(low) || low < 0xDC00U || low > 0xDFFFU) {
                        return false;
                    }
                    codepoint = 0x10000U +
                        ((codepoint - 0xD800U) << 10U) + (low - 0xDC00U);
                } else if (codepoint >= 0xDC00U && codepoint <= 0xDFFFU) {
                    return false;
                }
                appendUtf8(output, codepoint);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    [[nodiscard]] bool skipNumber() noexcept {
        const std::size_t start = mOffset;
        (void)consume('-');

        if (consume('0')) {
            // A leading zero cannot be followed by another integer digit.
            if (mOffset < mInput.size() &&
                mInput[mOffset] >= '0' && mInput[mOffset] <= '9') {
                return false;
            }
        } else {
            if (mOffset >= mInput.size() ||
                mInput[mOffset] < '1' || mInput[mOffset] > '9') {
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
                return false;
            }
        }
        return mOffset > start;
    }

    [[nodiscard]] bool skipLiteral(std::string_view literal) noexcept {
        if (mInput.substr(mOffset, literal.size()) != literal) {
            return false;
        }
        mOffset += literal.size();
        return true;
    }

    [[nodiscard]] bool skipObject(std::size_t depth) {
        if (depth > MaxJsonDepth || !consume('{')) {
            return false;
        }
        skipWhitespace();
        if (consume('}')) {
            return true;
        }
        while (mOffset < mInput.size()) {
            std::string ignoredKey;
            if (!parseString(ignoredKey)) {
                return false;
            }
            skipWhitespace();
            if (!consume(':')) {
                return false;
            }
            skipWhitespace();
            if (!skipValue(depth + 1U)) {
                return false;
            }
            skipWhitespace();
            if (consume('}')) {
                return true;
            }
            if (!consume(',')) {
                return false;
            }
            skipWhitespace();
        }
        return false;
    }

    [[nodiscard]] bool skipArray(std::size_t depth) {
        if (depth > MaxJsonDepth || !consume('[')) {
            return false;
        }
        skipWhitespace();
        if (consume(']')) {
            return true;
        }
        while (mOffset < mInput.size()) {
            if (!skipValue(depth + 1U)) {
                return false;
            }
            skipWhitespace();
            if (consume(']')) {
                return true;
            }
            if (!consume(',')) {
                return false;
            }
            skipWhitespace();
        }
        return false;
    }

    [[nodiscard]] bool skipValue(std::size_t depth) {
        if (depth > MaxJsonDepth) {
            return false;
        }
        skipWhitespace();
        if (mOffset >= mInput.size()) {
            return false;
        }

        switch (mInput[mOffset]) {
        case '"': {
            std::string ignored;
            return parseString(ignored);
        }
        case '{':
            return skipObject(depth);
        case '[':
            return skipArray(depth);
        case 't':
            return skipLiteral("true");
        case 'f':
            return skipLiteral("false");
        case 'n':
            return skipLiteral("null");
        default:
            return skipNumber();
        }
    }

    std::string_view mInput;
    std::size_t mOffset{0U};
};

[[nodiscard]] bool validUuid(std::string_view uuid) noexcept {
    if (uuid.size() != 32U) {
        return false;
    }
    for (char value : uuid) {
        if (!isHex(value)) {
            return false;
        }
    }
    return true;
}

} // namespace

std::string JavaHasJoinedVerifier::buildRequestUrl(
    std::string_view username,
    std::string_view server_hash,
    std::string_view client_ip,
    std::string& error
) {
    if (!validUsername(username)) {
        error = "Java username must contain 1-16 ASCII letters, digits, or underscores";
        return {};
    }
    if (!validServerHash(server_hash)) {
        error = "Minecraft server hash is malformed";
        return {};
    }

    std::string url(SessionServerEndpoint);
    url += "?username=" + percentEncode(username);
    url += "&serverId=" + percentEncode(server_hash);
    if (!client_ip.empty()) {
        if (client_ip.size() > 64U) {
            error = "Client IP field is too long";
            return {};
        }
        url += "&ip=" + percentEncode(client_ip);
    }
    error.clear();
    return url;
}

bool JavaHasJoinedVerifier::parseProfileResponse(
    std::string_view json,
    std::string_view requested_username,
    VerifiedJavaProfile& profile,
    std::string& error
) {
    if (json.empty() || json.size() > MaxResponseBytes) {
        error = "Session server response body is empty or too large";
        return false;
    }
    if (!validUsername(requested_username)) {
        error = "Requested Java username is malformed";
        return false;
    }

    std::string uuid;
    std::string name;
    JsonReader reader(json);
    if (!reader.parseProfile(uuid, name)) {
        error = "Session server returned malformed JSON or omitted profile identity";
        return false;
    }
    if (!validUuid(uuid)) {
        error = "Session server returned an invalid player UUID";
        return false;
    }
    if (!validUsername(name) || !equalAsciiInsensitive(name, requested_username)) {
        error = "Session server profile name does not match the requested Java username";
        return false;
    }

    for (char& value : uuid) {
        value = lowerAscii(value);
    }
    profile.uuid = std::move(uuid);
    profile.name = std::move(name);
    error.clear();
    return true;
}

bool JavaHasJoinedVerifier::verify(
    std::string_view username,
    std::string_view server_hash,
    std::string_view client_ip,
    JavaHttpGet const& http_get,
    VerifiedJavaProfile& profile,
    std::string& error
) {
    if (!http_get) {
        error = "No HTTPS session-server transport was supplied";
        return false;
    }

    const std::string url = buildRequestUrl(username, server_hash, client_ip, error);
    if (url.empty()) {
        return false;
    }

    JavaHttpResponse response;
    try {
        response = http_get(url);
    } catch (std::exception const& exception) {
        error = std::string("Session-server HTTPS request failed: ") + exception.what();
        return false;
    } catch (...) {
        error = "Session-server HTTPS request failed";
        return false;
    }

    if (!response.transport_error.empty()) {
        error = "Session-server HTTPS request failed: " + response.transport_error;
        return false;
    }
    if (response.status_code != 200) {
        if (response.status_code == 204 || response.status_code == 404) {
            error = "Session server did not find an active authenticated Java session";
        } else if (response.status_code == 403) {
            error = "Session server rejected the account's multiplayer authorization";
        } else {
            error = "Session server returned HTTP " + std::to_string(response.status_code);
        }
        return false;
    }

    return parseProfileResponse(response.body, username, profile, error);
}

} // namespace native::auth
