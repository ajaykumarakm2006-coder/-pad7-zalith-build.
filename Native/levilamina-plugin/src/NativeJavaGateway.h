#pragma once

#include "ll/api/mod/NativeMod.h"
#include "native/net/java_tcp_gateway.hpp"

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
    std::unique_ptr<native::net::JavaTcpGateway> mGateway;
};

} // namespace native_java_gateway
