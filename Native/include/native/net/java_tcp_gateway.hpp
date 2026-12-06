#pragma once

#include "native/net/tcp_server.hpp"
#include "native/protocol/java_session_manager.hpp"
#include "native/protocol/java_protocol_session.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <unordered_map>

namespace native::auth { class JavaEncryptionSession; }

namespace native::net {

struct JavaTcpGatewayConfig {
    TcpServerConfig tcp;
    protocol::JavaSessionManagerConfig sessions;
    // JSON body for the Java server-list status response. The gateway wraps it
    // in the required Java packet ID and VarInt string-length fields.
    std::string status_json{R"({"version":{"name":"Native development","protocol":0},"players":{"max":48,"online":0,"sample":[]},"description":{"text":"Native C++ test gateway"}})"};
};

struct JavaTcpGatewayCallbacks {
    std::function<void(ConnectionId)> on_connect;
    // Called for a syntactically valid Java Login Start. Return true only when
    // the application has taken ownership of this login and will continue
    // authentication/translation asynchronously or synchronously. If absent
    // or false, the gateway sends its explicit status-only Login Disconnect.
    // The parsed username/UUID are untrusted until Java online-mode auth passes.
    std::function<bool(ConnectionId, protocol::JavaProtocolResult const&)> on_login_start;
    // Called for a syntactically valid Encryption Response. The handler must
    // decrypt/validate the RSA fields, verify the token, call enableEncryption,
    // and begin the HTTPS session check before accepting the player.
    std::function<bool(ConnectionId, protocol::JavaProtocolResult const&)> on_encryption_response;
    // The payload excludes the outer Java VarInt frame length. Its span is
    // valid only during this callback. Return false to disconnect the client.
    std::function<bool(ConnectionId, protocol::JavaProtocolResult const&)> on_protocol_event;
    std::function<bool(ConnectionId, std::span<std::uint8_t const>)> on_packet;
    std::function<void(ConnectionId, DisconnectReason)> on_disconnect;
};

// Joins the bounded TCP transport to one incremental Java packet decoder per
// connection. It does not yet parse packet IDs or handle compression,
// encryption, authentication, or Bedrock gameplay translation.
class JavaTcpGateway final {
public:
    JavaTcpGateway() = default;
    ~JavaTcpGateway();

    JavaTcpGateway(JavaTcpGateway const&) = delete;
    JavaTcpGateway& operator=(JavaTcpGateway const&) = delete;

    [[nodiscard]] bool start(
        JavaTcpGatewayConfig config,
        JavaTcpGatewayCallbacks callbacks,
        std::string& error
    );

    void stop() noexcept;

    // Installs an already-validated Java AES/CFB8 stream for one connection.
    // All future incoming bytes are decrypted before framing, and all future
    // outgoing framed bytes are encrypted at the socket write boundary.
    [[nodiscard]] bool enableEncryption(
        ConnectionId connection,
        std::shared_ptr<auth::JavaEncryptionSession> session,
        std::string& error
    );

    [[nodiscard]] bool disconnect(
        ConnectionId connection,
        DisconnectReason reason = DisconnectReason::protocol_error
    );

    // Encodes one packet payload as VarInt length + payload, then queues it.
    [[nodiscard]] bool sendPacket(
        ConnectionId connection,
        std::span<std::uint8_t const> packetPayload
    );

    [[nodiscard]] bool isRunning() const noexcept { return mTransport.isRunning(); }
    [[nodiscard]] std::uint16_t boundPort() const noexcept { return mTransport.boundPort(); }

private:
    [[nodiscard]] std::shared_ptr<auth::JavaEncryptionSession> encryptionSessionFor(
        ConnectionId connection
    ) const;

    TcpServer mTransport;
    std::unique_ptr<protocol::JavaSessionManager> mSessions;
    std::unordered_map<ConnectionId, protocol::JavaProtocolSession> mProtocolSessions;
    JavaTcpGatewayCallbacks mCallbacks;
    mutable std::mutex mEncryptionMutex;
    std::unordered_map<ConnectionId, std::shared_ptr<auth::JavaEncryptionSession>> mEncryptionSessions;
    std::size_t mMaxFrameBytes{0U};
};

} // namespace native::net
