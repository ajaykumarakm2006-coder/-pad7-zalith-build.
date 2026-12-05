#include "mod/NativeJavaGateway.h"

#include "mod/JavaStatusListener.h"
#include "ll/api/mod/RegisterHelper.h"

namespace native_java_gateway {

NativeJavaGateway& NativeJavaGateway::getInstance() {
    static NativeJavaGateway instance;
    return instance;
}

NativeJavaGateway::NativeJavaGateway() : mSelf(*ll::mod::NativeMod::current()) {}

NativeJavaGateway::~NativeJavaGateway() = default;

bool NativeJavaGateway::load() {
    mSelf.getLogger().info("Native Java-to-Bedrock gateway prototype loading");
    return true;
}

bool NativeJavaGateway::enable() {
    mSelf.getLogger().info("Native Java-to-Bedrock gateway prototype enabling");
    mListener = std::make_unique<JavaStatusListener>(mSelf);
    return mListener->start();
}

bool NativeJavaGateway::disable() {
    if (mListener) {
        mListener->stop();
        mListener.reset();
    }
    mSelf.getLogger().info("Native Java-to-Bedrock gateway prototype disabled");
    return true;
}

} // namespace native_java_gateway

LL_REGISTER_MOD(native_java_gateway::NativeJavaGateway, native_java_gateway::NativeJavaGateway::getInstance());
