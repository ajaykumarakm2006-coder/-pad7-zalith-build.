#include "native/net/java_tcp_gateway.hpp"

#include "native/protocol/java_var_int.hpp"
#include "native/auth/java_encryption_session.hpp"

#include <exception>
#include <limits>
#include <utility>

namespace native::net {

JavaTcpGateway::~JavaTcpGateway() {
    stop();
}

bool JavaTcpGateway::start(
    JavaTcpGatewayConfig config,
    JavaTcpGatewayCallbacks callbacks,
    std::string& error
) {
    if (mTransport.isRunning()) {
        error = "Java TCP gateway is already running";
        return false;
    }

    if (config.tcp.max_connections == 0U ||
        config.tcp.max_connections > config.sessions.max_sessions) {
        error = "TCP connection limit must be non-zero and not exceed Java session limit";
        return false;
    }
    if (config.sessions.max_frame_bytes >
        static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
        error = "Java frame size exceeds signed VarInt range";
        return false;
    }

    try {
        mSessions = std::make_unique<protocol::JavaSessionManager>(config.sessions);
    } catch (std::exception const& exception) {
        error = std::string("invalid Java session configuration: ") + exception.what();
        return false;
    }

    if (config.status_json.empty() || config.status_json.size() + 6U > config.sessions.max_frame_bytes) {
        mSessions.reset();
        error = "status_json is empty or exceeds the configured Java frame size";
        return false;
    }

    mMaxFrameBytes = config.sessions.max_frame_bytes;
    const std::string statusJson = std::move(config.status_json);
    mCallbacks = std::move(callbacks);

    TcpServerCallbacks transportCallbacks;
    transportCallbacks.on_connect = [this](ConnectionId connection) {
        if (!mSessions || !mSessions->open(connection)) {
            (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
            return;
        }
        mProtocolSessions.try_emplace(connection);
        if (mCallbacks.on_connect) {
            mCallbacks.on_connect(connection);
        }
    };

    transportCallbacks.on_data = [this, statusJson](ConnectionId connection, std::span<std::uint8_t const> bytes) {
        std::vector<std::uint8_t> decrypted;
        std::span<std::uint8_t const> inputBytes = bytes;
        if (auto encryption = encryptionSessionFor(connection)) {
            std::string encryptionError;
            if (!encryption->decrypt(bytes, decrypted, encryptionError)) {
                (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                return;
            }
            inputBytes = decrypted;
        }

        if (!mSessions) {
            (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
            return;
        }

        std::vector<std::vector<std::uint8_t>> completedFrames;
        const auto status = mSessions->feed(connection, inputBytes, completedFrames);
        if (status != protocol::SessionFeedStatus::ok) {
            (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
            return;
        }

        for (auto const& frame : completedFrames) {
            const auto protocolSession = mProtocolSessions.find(connection);
            if (protocolSession == mProtocolSessions.end()) {
                (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                return;
            }

            const auto protocolResult = protocolSession->second.processPacket(frame);
            if (!protocolResult.ok()) {
                (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                return;
            }
            if (protocolResult.event == protocol::JavaProtocolEvent::login_start) {
                const bool handedOff =
                    mCallbacks.on_login_start &&
                    mCallbacks.on_login_start(connection, protocolResult);
                if (!handedOff) {
                    // Preserve the status-only behaviour until an application
                    // installs an authentication/session handler.
                    const std::string reason =
                        R"json({"text":"Native test endpoint is status-only. Java login and gameplay translation are not enabled yet."})json";
                    auto disconnectPacket = protocol::encodeVarInt(0);
                    const auto reasonLength =
                        protocol::encodeVarInt(static_cast<std::int32_t>(reason.size()));
                    disconnectPacket.insert(
                        disconnectPacket.end(), reasonLength.begin(), reasonLength.end()
                    );
                    disconnectPacket.insert(disconnectPacket.end(), reason.begin(), reason.end());
                    if (!sendPacket(connection, disconnectPacket)) {
                        (void)mTransport.disconnect(connection, DisconnectReason::io_error);
                    }
                    return;
                }
                // The handler accepted ownership. Continue through the common
                // protocol-event/raw-packet callbacks below without sending a
                // default disconnect.
            }

            if (protocolResult.event == protocol::JavaProtocolEvent::encryption_response) {
                const bool accepted =
                    mCallbacks.on_encryption_response &&
                    mCallbacks.on_encryption_response(connection, protocolResult);
                if (!accepted) {
                    (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                    return;
                }
            }

            if (protocolResult.event == protocol::JavaProtocolEvent::status_request) {
                auto statusPacket = protocol::encodeVarInt(0);
                const auto jsonLength = protocol::encodeVarInt(static_cast<std::int32_t>(statusJson.size()));
                statusPacket.insert(statusPacket.end(), jsonLength.begin(), jsonLength.end());
                statusPacket.insert(statusPacket.end(), statusJson.begin(), statusJson.end());
                if (!sendPacket(connection, statusPacket)) {
                    (void)mTransport.disconnect(connection, DisconnectReason::io_error);
                    return;
                }
            } else if (protocolResult.event == protocol::JavaProtocolEvent::status_ping) {
                std::vector<std::uint8_t> pingPacket;
                pingPacket.reserve(9U);
                pingPacket.push_back(0x01U);
                pingPacket.insert(
                    pingPacket.end(),
                    protocolResult.ping_payload.begin(),
                    protocolResult.ping_payload.end()
                );
                if (!sendPacket(connection, pingPacket)) {
                    (void)mTransport.disconnect(connection, DisconnectReason::io_error);
                    return;
                }
            }

            if (mCallbacks.on_protocol_event &&
                !mCallbacks.on_protocol_event(connection, protocolResult)) {
                (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                return;
            }
            if (mCallbacks.on_packet && !mCallbacks.on_packet(connection, frame)) {
                (void)mTransport.disconnect(connection, DisconnectReason::protocol_error);
                return;
            }
        }
    };

    transportCallbacks.on_prepare_write = [this](
        ConnectionId connection,
        std::span<std::uint8_t const> bytes,
        std::vector<std::uint8_t>& prepared
    ) {
        if (auto encryption = encryptionSessionFor(connection)) {
            std::string encryptionError;
            return encryption->encrypt(bytes, prepared, encryptionError);
        }
        prepared.assign(bytes.begin(), bytes.end());
        return true;
    };

    transportCallbacks.on_disconnect = [this](ConnectionId connection, DisconnectReason reason) {
        if (mSessions) {
            mSessions->close(connection);
        }
        mProtocolSessions.erase(connection);
        {
            std::lock_guard lock(mEncryptionMutex);
            mEncryptionSessions.erase(connection);
        }
        if (mCallbacks.on_disconnect) {
            mCallbacks.on_disconnect(connection, reason);
        }
    };

    if (!mTransport.start(std::move(config.tcp), std::move(transportCallbacks), error)) {
        mSessions.reset();
        mMaxFrameBytes = 0U;
        mCallbacks = {};
        return false;
    }

    error.clear();
    return true;
}

void JavaTcpGateway::stop() noexcept {
    // TcpServer::stop joins the I/O thread, so no callback can still be
    // accessing the session manager when it is cleared below.
    mTransport.stop();
    if (mSessions) {
        mSessions->clear();
        mSessions.reset();
    }
    mCallbacks = {};
    mProtocolSessions.clear();
    {
        std::lock_guard lock(mEncryptionMutex);
        mEncryptionSessions.clear();
    }
    mMaxFrameBytes = 0U;
}

std::shared_ptr<auth::JavaEncryptionSession> JavaTcpGateway::encryptionSessionFor(
    ConnectionId connection
) const {
    std::lock_guard lock(mEncryptionMutex);
    const auto found = mEncryptionSessions.find(connection);
    return found == mEncryptionSessions.end() ? nullptr : found->second;
}

bool JavaTcpGateway::enableEncryption(
    ConnectionId connection,
    std::shared_ptr<auth::JavaEncryptionSession> session,
    std::string& error
) {
    if (!session || !session->isEnabled()) {
        error = "Cannot enable a null or unvalidated Java encryption session";
        return false;
    }
    if (!mTransport.send(connection, {})) {
        error = "Java TCP connection is no longer active";
        return false;
    }

    {
        std::lock_guard lock(mEncryptionMutex);
        if (mEncryptionSessions.contains(connection)) {
            error = "Java encryption is already enabled for this connection";
            return false;
        }
        mEncryptionSessions.emplace(connection, std::move(session));
    }
    error.clear();
    return true;
}

bool JavaTcpGateway::disconnect(
    ConnectionId connection,
    DisconnectReason reason
) {
    return mTransport.disconnect(connection, reason);
}

bool JavaTcpGateway::sendPacket(
    ConnectionId connection,
    std::span<std::uint8_t const> packetPayload
) {
    if (!mTransport.isRunning() ||
        packetPayload.empty() ||
        packetPayload.size() > mMaxFrameBytes ||
        packetPayload.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
        return false;
    }

    auto wire = protocol::encodeVarInt(static_cast<std::int32_t>(packetPayload.size()));
    wire.insert(wire.end(), packetPayload.begin(), packetPayload.end());
    return mTransport.send(connection, wire);
}

} // namespace native::net
