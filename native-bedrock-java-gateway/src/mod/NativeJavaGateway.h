#pragma once

#include "ll/api/mod/NativeMod.h"

#include <memory>

namespace native_java_gateway {

class JavaStatusListener;

class NativeJavaGateway {
public:
    static NativeJavaGateway& getInstance();

    NativeJavaGateway();
    ~NativeJavaGateway();

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod&                 mSelf;
    std::unique_ptr<JavaStatusListener> mListener;
};

} // namespace native_java_gateway
