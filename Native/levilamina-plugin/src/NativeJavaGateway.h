#pragma once

#include "ll/api/mod/NativeMod.h"
#include "native/net/java_tcp_gateway.hpp"
#include "native/auth/java_login_authenticator.hpp"

#include <memory>

namespace native_java_gateway {

class NativeJavaGateway final {
public:
    static NativeJavaGateway& getInstance();

    NativeJavaGateway();

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
    // Member order is intentional: the gateway is destroyed before the
    // authenticator so its disconnect callbacks never reference a dead object.
    std::unique_ptr<native::auth::JavaLoginAuthenticator> mAuthenticator;
    std::unique_ptr<native::net::JavaTcpGateway> mGateway;
};

} // namespace native_java_gateway
