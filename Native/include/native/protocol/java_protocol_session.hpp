#pragma once

#include "native/protocol/java_var_int.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace native::protocol {

enum class JavaNextState {
    status = 1,
    login = 2,
};

enum class JavaProtocolState {
    awaiting_handshake,
    status,
    login,
    login_start_received,
    encryption_response_received,
    configuration,
    closed,
};

enum class JavaProtocolEvent {
    none,
    handshake_accepted,
    status_request,
    status_ping,
    login_start,
    encryption_response,
    login_acknowledged,
};

enum class JavaProtocolError {
    none,
    malformed_packet_id,
    unexpected_packet,
    malformed_handshake,
    unsupported_next_state,
    malformed_status_request,
    malformed_status_ping,
    malformed_login_start,
    malformed_encryption_response,
    session_closed,
};

struct JavaHandshakeInfo {
    std::int32_t protocol_version{0};
    std::string server_address;
    std::uint16_t server_port{0};
    JavaNextState next_state{JavaNextState::status};
};

struct JavaProtocolResult {
    JavaProtocolEvent event{JavaProtocolEvent::none};
    JavaProtocolError error{JavaProtocolError::none};
    JavaHandshakeInfo handshake;
    std::array<std::uint8_t, 8> ping_payload{};
    // Parsed transport identity fields only; these are untrusted until a
    // separate online-mode session verification step succeeds.
    std::string login_username;
    std::array<std::uint8_t, 16> login_uuid{};
    std::vector<std::uint8_t> encrypted_shared_secret;
    std::vector<std::uint8_t> encrypted_verify_token;

    [[nodiscard]] bool ok() const noexcept { return error == JavaProtocolError::none; }
};

// Minimal version-independent outer Java connection state machine.
// Handles the handshake envelope, status request/ping, Login Start, and the
// RSA-encrypted Encryption Response schema.
// Login name/UUID are untrusted identifiers until online-mode auth succeeds.
class JavaProtocolSession final {
public:
    static constexpr std::size_t MaxHandshakeAddressBytes = 1020U;
    static constexpr std::size_t MaxLoginStartNameBytes = 64U;
    static constexpr std::size_t MaxLoginStartPayloadBytes = 82U;
    static constexpr std::size_t MaxEncryptedArrayBytes = 512U;

    [[nodiscard]] JavaProtocolResult processPacket(std::span<std::uint8_t const> payload);

    [[nodiscard]] JavaProtocolState state() const noexcept { return mState; }
    [[nodiscard]] JavaHandshakeInfo const& handshake() const noexcept { return mHandshake; }

    void close() noexcept { mState = JavaProtocolState::closed; }

private:
    JavaProtocolState mState{JavaProtocolState::awaiting_handshake};
    JavaHandshakeInfo mHandshake;
};

} // namespace native::protocol
