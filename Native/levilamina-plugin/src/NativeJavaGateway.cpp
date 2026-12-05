#include "NativeJavaGateway.h"

#include "ll/api/mod/RegisterHelper.h"

#include <string>
#include <utility>

namespace native_java_gateway {

NativeJavaGateway& NativeJavaGateway::getInstance() {
    static NativeJavaGateway instance;
    return instance;
}

NativeJavaGateway::NativeJavaGateway() : mSelf(*ll::mod::NativeMod::current()) {}

bool NativeJavaGateway::load() {
    mSelf.getLogger().info("Native C++ Java gateway module loaded");
    return true;
}

bool NativeJavaGateway::enable() {
    if (mGateway && mGateway->isRunning()) {
        return true;
    }

    native::net::JavaTcpGatewayConfig config;
    config.tcp.bind_address = "127.0.0.1";
    config.tcp.port = 25579U;
    config.tcp.max_connections = 8U;
    config.tcp.max_queued_bytes_per_connection = 64U * 1024U;
    config.tcp.max_queued_bytes_total = 512U * 1024U;
    config.tcp.idle_timeout = std::chrono::seconds(15);
    config.sessions.max_sessions = 8U;
    config.sessions.max_frame_bytes = 64U * 1024U;
    config.sessions.max_total_buffered_bytes = 512U * 1024U;
    config.sessions.max_input_chunk_bytes = 16U * 1024U;
    config.status_json =
        R"json({"version":{"name":"26.3 (Native BDS test module)","protocol":777},)"
        R"json("players":{"max":8,"online":0,"sample":[]},)"
        R"json("description":{"text":"Native module inside isolated BDS - status only; login disabled"}})json";

    auto gateway = std::make_unique<native::net::JavaTcpGateway>();
    std::string error;
    if (!gateway->start(std::move(config), {}, error)) {
        mSelf.getLogger().error("Native Java gateway failed to start: {}", error);
        return false;
    }

    mGateway = std::move(gateway);
    mSelf.getLogger().info(
        "Native C++ Java status listener started inside isolated BDS on 127.0.0.1:{}",
        mGateway->boundPort()
    );
    return true;
}

bool NativeJavaGateway::disable() {
    if (mGateway) {
        mGateway->stop();
        mGateway.reset();
    }
    mSelf.getLogger().info("Native C++ Java gateway module stopped");
    return true;
}

} // namespace native_java_gateway

LL_REGISTER_MOD(
    native_java_gateway::NativeJavaGateway,
    native_java_gateway::NativeJavaGateway::getInstance()
);
