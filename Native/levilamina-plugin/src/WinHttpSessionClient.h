#pragma once

#include "native/auth/java_has_joined_verifier.hpp"

#include <string>

namespace native_java_gateway {

// Windows BDS adapter transport for Mojang's HTTPS session-server API.
// Certificate validation is left enabled in WinHTTP; only HTTPS URLs are
// accepted. Run this function on an authentication worker, never the socket
// I/O thread.
class WinHttpSessionClient final {
public:
    [[nodiscard]] static native::auth::JavaHttpResponse get(
        std::string const& url
    );
};

} // namespace native_java_gateway
