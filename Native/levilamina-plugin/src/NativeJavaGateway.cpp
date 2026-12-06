#include "NativeJavaGateway.h"

#include "WinHttpSessionClient.h"

#include "ll/api/mod/RegisterHelper.h"
#include "native/protocol/java_var_int.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace native_java_gateway {
namespace {

[[nodiscard]] std::vector<std::uint8_t> makeLoginDisconnect(std::string const& reason) {
    std::vector<std::uint8_t> packet;
    const auto packetId = native::protocol::encodeVarInt(0);
    const auto reasonLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(reason.size())
    );
    packet.insert(packet.end(), packetId.begin(), packetId.end());
    packet.insert(packet.end(), reasonLength.begin(), reasonLength.end());
    packet.insert(packet.end(), reason.begin(), reason.end());
    return packet;
}

} // namespace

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
        R"json({"version":{"name":"26.3 (Native BDS auth-test module)","protocol":777},)json"
        R"json("players":{"max":8,"online":0,"sample":[]},)json"
        R"json("description":{"text":"Native C++ module - online-mode auth test only; gameplay unavailable"}})json";

    auto gateway = std::make_unique<native::net::JavaTcpGateway>();
    auto* gatewayPtr = gateway.get();

    native::auth::JavaLoginAuthenticatorCallbacks authCallbacks;
    authCallbacks.on_authenticated = [this, gatewayPtr](
        native::net::ConnectionId connection,
        native::auth::VerifiedJavaProfile const& profile,
        std::array<std::uint8_t, 16> const&
    ) {
        mSelf.getLogger().info(
            "Native Java online-mode authentication succeeded for {} ({}); "
            "Bedrock account mapping / BDS player injection is not active yet",
            profile.name,
            profile.uuid
        );

        // Do not create a fake player or bypass the existing Bedrock account
        // mapping. Return a clear encrypted disconnect until the BDS adapter
        // and linked Bedrock-account flow have passed isolated runtime tests.
        const std::string reason =
            R"json({"text":"Java online-mode authentication succeeded. Native Bedrock account mapping and BDS player integration are still under development."})json";
        const auto packet = makeLoginDisconnect(reason);
        if (!gatewayPtr->sendPacket(connection, packet)) {
            (void)gatewayPtr->disconnect(
                connection,
                native::net::DisconnectReason::protocol_error
            );
        }
    };
    authCallbacks.on_rejected = [this](
        native::net::ConnectionId connection,
        std::string const& reason
    ) {
        mSelf.getLogger().warn(
            "Native Java online-mode authentication rejected connection {}: {}",
            connection,
            reason
        );
    };

    native::auth::JavaLoginAuthenticatorConfig authConfig;
    authConfig.worker_count = 2U;
    authConfig.max_pending_verifications = 8U;
    auto authenticator = std::make_unique<native::auth::JavaLoginAuthenticator>(
        *gateway,
        [](std::string const& url) {
            return WinHttpSessionClient::get(url);
        },
        std::move(authCallbacks),
        std::move(authConfig)
    );
    auto* authenticatorPtr = authenticator.get();

    native::net::JavaTcpGatewayCallbacks gatewayCallbacks;
    gatewayCallbacks.on_login_start = [authenticatorPtr](
        native::net::ConnectionId connection,
        native::protocol::JavaProtocolResult const& event
    ) {
        return authenticatorPtr->onLoginStart(connection, event);
    };
    gatewayCallbacks.on_encryption_response = [authenticatorPtr](
        native::net::ConnectionId connection,
        native::protocol::JavaProtocolResult const& event
    ) {
        return authenticatorPtr->onEncryptionResponse(connection, event);
    };
    gatewayCallbacks.on_disconnect = [authenticatorPtr](
        native::net::ConnectionId connection,
        native::net::DisconnectReason
    ) {
        authenticatorPtr->onDisconnect(connection);
    };

    std::string error;
    if (!gateway->start(std::move(config), std::move(gatewayCallbacks), error)) {
        authenticator->stop();
        mSelf.getLogger().error("Native Java gateway failed to start: {}", error);
        return false;
    }

    mAuthenticator = std::move(authenticator);
    mGateway = std::move(gateway);
    mSelf.getLogger().info(
        "Native C++ Java auth-test listener started inside isolated BDS on 127.0.0.1:{}; "
        "successful profiles are verified then explicitly disconnected because gameplay injection is not ready",
        mGateway->boundPort()
    );
    return true;
}

bool NativeJavaGateway::disable() {
    // Stop the gateway first while its disconnect callback target is alive.
    if (mGateway) {
        mGateway->stop();
    }
    if (mAuthenticator) {
        mAuthenticator->stop();
        mAuthenticator.reset();
    }
    if (mGateway) {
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
