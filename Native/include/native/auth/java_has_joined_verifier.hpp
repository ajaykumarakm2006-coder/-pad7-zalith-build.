#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace native::auth {

struct JavaHttpResponse {
    int status_code{0};
    std::string body;
    std::string transport_error;
};

using JavaHttpGet = std::function<JavaHttpResponse(std::string const& url)>;

struct VerifiedJavaProfile {
    // Mojang's session server returns the UUID as 32 hexadecimal characters.
    std::string uuid;
    std::string name;
};

class JavaHasJoinedVerifier final {
public:
    // Builds the official HTTPS hasJoined URL. client_ip is optional and
    // should only be provided when the server deliberately binds sessions to
    // the connecting IP (prevent-proxy-connections semantics).
    [[nodiscard]] static std::string buildRequestUrl(
        std::string_view username,
        std::string_view server_hash,
        std::string_view client_ip,
        std::string& error
    );

    // Parses and validates a successful hasJoined response body. The response
    // UUID and name are checked independently of the client-supplied Login
    // Start UUID; that field is not trusted for online-mode identity.
    [[nodiscard]] static bool parseProfileResponse(
        std::string_view json,
        std::string_view requested_username,
        VerifiedJavaProfile& profile,
        std::string& error
    );

    // Calls the supplied HTTPS GET transport and validates the returned profile.
    // The transport is injected so tests can use deterministic mock responses.
    [[nodiscard]] static bool verify(
        std::string_view username,
        std::string_view server_hash,
        std::string_view client_ip,
        JavaHttpGet const& http_get,
        VerifiedJavaProfile& profile,
        std::string& error
    );
};

} // namespace native::auth
