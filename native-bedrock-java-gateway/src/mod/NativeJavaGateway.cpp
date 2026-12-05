#include "mod/NativeJavaGateway.h"

#include "mod/JavaStatusListener.h"
#include "ll/api/mod/RegisterHelper.h"

#ifdef NATIVE_GATEWAY_PACKET_PIPE_SMOKE_TEST
#include "mod/PacketPipeSmokeTest.h"
#endif

#ifdef NATIVE_GATEWAY_NETWORK_REGISTRATION_SMOKE_TEST
#include "mod/NetworkRegistrationSmokeTest.h"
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

#ifdef NATIVE_GATEWAY_PACKET_PIPE_SMOKE_TEST
    if (!runPacketPipeSmokeTest(mSelf)) {
        return false;
    }
#endif

#ifdef NATIVE_GATEWAY_NETWORK_REGISTRATION_SMOKE_TEST
    if (!runNetworkRegistrationSmokeTest(mSelf)) {
        return false;
    }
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
