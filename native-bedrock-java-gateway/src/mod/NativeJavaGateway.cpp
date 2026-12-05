#include "mod/NativeJavaGateway.h"

#include "mod/JavaStatusListener.h"
#include "ll/api/mod/RegisterHelper.h"

#ifdef NATIVE_GATEWAY_PEER_PROBE
#include "mod/NetworkPeerRegistrationProbe.h"
#endif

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
    if (!mListener->start()) {
        return false;
    }

#ifdef NATIVE_GATEWAY_PEER_PROBE
    // This compile-time-only probe is enabled by the isolated test CI build.
    // It is disabled in ordinary builds and never fabricates a player.
    (void)runNetworkPeerRegistrationProbe(mSelf);
#endif

    return true;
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
