#include "native/protocol/java_protocol_session.hpp"

#include <limits>
#include <utility>

namespace native::protocol {
namespace {

[[nodiscard]] bool readVarInt(
    std::span<std::uint8_t const> input,
    std::size_t& offset,
    std::int32_t& value
) noexcept {
    if (offset > input.size()) {
        return false;
    }
    const auto result = decodeVarInt(input.subspan(offset));
    if (result.status != VarIntStatus::complete ||
        result.bytes_consumed > input.size() - offset) {
        return false;
    }
    value = result.value;
    offset += result.bytes_consumed;
    return true;
}

[[nodiscard]] bool validUtf8(std::span<std::uint8_t const> bytes) noexcept {
    std::size_t i = 0U;
    while (i < bytes.size()) {
        const std::uint8_t first = bytes[i];
        if (first <= 0x7FU) {
            ++i;
            continue;
        }

        std::uint32_t codepoint = 0U;
        std::size_t continuationCount = 0U;
        if (first >= 0xC2U && first <= 0xDFU) {
            codepoint = static_cast<std::uint32_t>(first & 0x1FU);
            continuationCount = 1U;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            codepoint = static_cast<std::uint32_t>(first & 0x0FU);
            continuationCount = 2U;
        } else if (first >= 0xF0U && first <= 0xF4U) {
            codepoint = static_cast<std::uint32_t>(first & 0x07U);
            continuationCount = 3U;
        } else {
            return false;
        }

        if (continuationCount > bytes.size() - i - 1U) {
            return false;
        }

        for (std::size_t j = 1U; j <= continuationCount; ++j) {
            const std::uint8_t next = bytes[i + j];
            if ((next & 0xC0U) != 0x80U) {
                return false;
            }
            codepoint = (codepoint << 6U) | static_cast<std::uint32_t>(next & 0x3FU);
        }

        if ((continuationCount == 1U && codepoint < 0x80U) ||
            (continuationCount == 2U && codepoint < 0x800U) ||
            (continuationCount == 3U && codepoint < 0x10000U) ||
            (codepoint >= 0xD800U && codepoint <= 0xDFFFU) ||
            codepoint > 0x10FFFFU) {
            return false;
        }
        i += continuationCount + 1U;
    }
    return true;
}

[[nodiscard]] bool readHandshakeString(
    std::span<std::uint8_t const> input,
    std::size_t& offset,
    std::string& value
) {
    std::int32_t signedLength = 0;
    if (!readVarInt(input, offset, signedLength) || signedLength < 0) {
        return false;
    }

    const auto length = static_cast<std::size_t>(signedLength);
    if (length > JavaProtocolSession::MaxHandshakeAddressBytes ||
        length > input.size() - offset) {
        return false;
    }

    const auto bytes = input.subspan(offset, length);
    if (!validUtf8(bytes)) {
        return false;
    }

    if (length == 0U) {
        value.clear();
    } else {
        value.assign(reinterpret_cast<char const*>(bytes.data()), bytes.size());
    }
    offset += length;
    return true;
}


[[nodiscard]] bool readByteArray(
    std::span<std::uint8_t const> input,
    std::size_t& offset,
    std::vector<std::uint8_t>& value
) {
    std::int32_t signedLength = 0;
    if (!readVarInt(input, offset, signedLength) || signedLength <= 0) {
        return false;
    }
    const auto length = static_cast<std::size_t>(signedLength);
    if (length > JavaProtocolSession::MaxEncryptedArrayBytes ||
        length > input.size() - offset) {
        return false;
    }
    value.assign(input.begin() + static_cast<std::ptrdiff_t>(offset),
        input.begin() + static_cast<std::ptrdiff_t>(offset + length));
    offset += length;
    return true;
}

[[nodiscard]] bool readLoginStartName(
    std::span<std::uint8_t const> input,
    std::size_t& offset,
    std::string& value
) {
    std::int32_t signedLength = 0;
    if (!readVarInt(input, offset, signedLength) || signedLength <= 0) {
        return false;
    }

    const auto length = static_cast<std::size_t>(signedLength);
    if (length > JavaProtocolSession::MaxLoginStartNameBytes ||
        length > input.size() - offset) {
        return false;
    }

    const auto bytes = input.subspan(offset, length);
    if (!validUtf8(bytes)) {
        return false;
    }

    std::size_t codepoints = 0U;
    for (std::uint8_t byte : bytes) {
        if ((byte & 0xC0U) != 0x80U) {
            ++codepoints;
        }
    }
    if (codepoints == 0U || codepoints > 16U) {
        return false;
    }

    value.assign(reinterpret_cast<char const*>(bytes.data()), bytes.size());
    offset += length;
    return true;
}

[[nodiscard]] JavaProtocolResult fail(JavaProtocolError error) {
    JavaProtocolResult result;
    result.error = error;
    return result;
}

} // namespace

JavaProtocolResult JavaProtocolSession::processPacket(std::span<std::uint8_t const> payload) {
    if (mState == JavaProtocolState::closed) {
        return fail(JavaProtocolError::session_closed);
    }

    std::size_t offset = 0U;
    std::int32_t packetId = 0;
    if (!readVarInt(payload, offset, packetId) || packetId < 0) {
        mState = JavaProtocolState::closed;
        return fail(JavaProtocolError::malformed_packet_id);
    }

    if (mState == JavaProtocolState::awaiting_handshake) {
        if (packetId != 0) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::unexpected_packet);
        }

        JavaHandshakeInfo handshake;
        if (!readVarInt(payload, offset, handshake.protocol_version) ||
            !readHandshakeString(payload, offset, handshake.server_address) ||
            payload.size() - offset < 2U) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::malformed_handshake);
        }

        handshake.server_port = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(payload[offset]) << 8U) |
            static_cast<std::uint16_t>(payload[offset + 1U])
        );
        offset += 2U;

        std::int32_t nextState = 0;
        if (!readVarInt(payload, offset, nextState) || offset != payload.size()) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::malformed_handshake);
        }

        if (nextState == static_cast<std::int32_t>(JavaNextState::status)) {
            handshake.next_state = JavaNextState::status;
            mState = JavaProtocolState::status;
        } else if (nextState == static_cast<std::int32_t>(JavaNextState::login)) {
            handshake.next_state = JavaNextState::login;
            mState = JavaProtocolState::login;
        } else {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::unsupported_next_state);
        }

        mHandshake = std::move(handshake);
        JavaProtocolResult result;
        result.event = JavaProtocolEvent::handshake_accepted;
        result.handshake = mHandshake;
        return result;
    }

    if (mState == JavaProtocolState::status) {
        if (packetId == 0 && offset == payload.size()) {
            JavaProtocolResult result;
            result.event = JavaProtocolEvent::status_request;
            return result;
        }
        if (packetId == 1 && payload.size() - offset == 8U) {
            JavaProtocolResult result;
            result.event = JavaProtocolEvent::status_ping;
            for (std::size_t i = 0U; i < result.ping_payload.size(); ++i) {
                result.ping_payload[i] = payload[offset + i];
            }
            return result;
        }

        mState = JavaProtocolState::closed;
        return fail(packetId == 0
            ? JavaProtocolError::malformed_status_request
            : JavaProtocolError::malformed_status_ping);
    }

    if (mState == JavaProtocolState::login) {
        if (packetId != 0 || payload.size() - offset > MaxLoginStartPayloadBytes) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::malformed_login_start);
        }

        JavaProtocolResult result;
        if (!readLoginStartName(payload, offset, result.login_username) ||
            payload.size() - offset != result.login_uuid.size()) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::malformed_login_start);
        }
        for (std::size_t i = 0U; i < result.login_uuid.size(); ++i) {
            result.login_uuid[i] = payload[offset + i];
        }

        result.event = JavaProtocolEvent::login_start;
        mState = JavaProtocolState::login_start_received;
        return result;
    }

    if (mState == JavaProtocolState::login_start_received) {
        if (packetId != 1) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::unexpected_packet);
        }

        JavaProtocolResult result;
        if (!readByteArray(payload, offset, result.encrypted_shared_secret) ||
            !readByteArray(payload, offset, result.encrypted_verify_token) ||
            offset != payload.size()) {
            mState = JavaProtocolState::closed;
            return fail(JavaProtocolError::malformed_encryption_response);
        }
        result.event = JavaProtocolEvent::encryption_response;
        mState = JavaProtocolState::encryption_response_received;
        return result;
    }

    if (mState == JavaProtocolState::encryption_response_received) {
        if (packetId == 3 && offset == payload.size()) {
            JavaProtocolResult result;
            result.event = JavaProtocolEvent::login_acknowledged;
            mState = JavaProtocolState::configuration;
            return result;
        }
    }

    mState = JavaProtocolState::closed;
    return fail(JavaProtocolError::unexpected_packet);
}

} // namespace native::protocol
