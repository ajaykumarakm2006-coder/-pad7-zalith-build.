#include "native/protocol/java_protocol_session.hpp"
#include "native/protocol/java_var_int.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using native::protocol::JavaProtocolError;
using native::protocol::JavaProtocolEvent;
using native::protocol::JavaProtocolSession;
using native::protocol::JavaProtocolState;
using native::protocol::JavaNextState;
using native::protocol::encodeVarInt;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void appendVarInt(std::vector<std::uint8_t>& out, std::int32_t value) {
    const auto encoded = encodeVarInt(value);
    out.insert(out.end(), encoded.begin(), encoded.end());
}

std::vector<std::uint8_t> makeHandshake(std::int32_t protocol, std::string const& address,
                                        std::uint16_t port, std::int32_t nextState) {
    std::vector<std::uint8_t> packet;
    appendVarInt(packet, 0); // Handshake packet ID.
    appendVarInt(packet, protocol);
    appendVarInt(packet, static_cast<std::int32_t>(address.size()));
    packet.insert(packet.end(), address.begin(), address.end());
    packet.push_back(static_cast<std::uint8_t>((port >> 8U) & 0xFFU));
    packet.push_back(static_cast<std::uint8_t>(port & 0xFFU));
    appendVarInt(packet, nextState);
    return packet;
}

void testStatusHandshakeAndPing() {
    JavaProtocolSession session;
    const auto handshake = makeHandshake(767, "localhost", 25565,
        static_cast<std::int32_t>(JavaNextState::status));
    const auto result = session.processPacket(handshake);

    check(result.ok(), "valid status handshake was rejected");
    check(result.event == JavaProtocolEvent::handshake_accepted, "handshake event missing");
    check(result.handshake.protocol_version == 767, "protocol version parsed incorrectly");
    check(result.handshake.server_address == "localhost", "server address parsed incorrectly");
    check(result.handshake.server_port == 25565U, "server port parsed incorrectly");
    check(session.state() == JavaProtocolState::status, "session did not enter status state");

    const std::vector<std::uint8_t> statusRequest{0x00U};
    const auto status = session.processPacket(statusRequest);
    check(status.ok() && status.event == JavaProtocolEvent::status_request,
        "status request was not recognized");

    const std::vector<std::uint8_t> ping{
        0x01U, 0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U, 0x70U, 0x80U
    };
    const auto pingResult = session.processPacket(ping);
    check(pingResult.ok() && pingResult.event == JavaProtocolEvent::status_ping,
        "status ping was not recognized");
    check(pingResult.ping_payload[0] == 0x10U && pingResult.ping_payload[7] == 0x80U,
        "status ping payload did not round-trip");
}

void testLoginHandshakeOnlyIdentifiesLoginStart() {
    JavaProtocolSession session;
    const auto handshake = makeHandshake(767, "test.example", 25565,
        static_cast<std::int32_t>(JavaNextState::login));
    const auto result = session.processPacket(handshake);
    check(result.ok(), "valid login handshake was rejected");
    check(session.state() == JavaProtocolState::login, "session did not enter login state");

    // The payload is deliberately opaque here. Authentication is a separate,
    // not-yet-implemented stage and must never be inferred from this event.
    const std::vector<std::uint8_t> loginStart{0x00U, 0x01U, 0x41U};
    const auto login = session.processPacket(loginStart);
    check(login.ok() && login.event == JavaProtocolEvent::login_start,
        "login start packet was not identified");
    check(session.state() == JavaProtocolState::login_start_received,
        "session did not record Login Start");
}

void testMalformedHandshakeAndUnsupportedStateCloseSession() {
    {
        JavaProtocolSession session;
        const std::vector<std::uint8_t> wrongPacket{0x01U};
        const auto result = session.processPacket(wrongPacket);
        check(result.error == JavaProtocolError::unexpected_packet,
            "unexpected first packet was not rejected");
        check(session.state() == JavaProtocolState::closed, "malformed session was not closed");
    }

    {
        JavaProtocolSession session;
        const auto handshake = makeHandshake(767, "localhost", 25565, 3);
        const auto result = session.processPacket(handshake);
        check(result.error == JavaProtocolError::unsupported_next_state,
            "unsupported handshake state was not rejected");
    }

    {
        JavaProtocolSession session;
        const std::string invalidUtf8("\xC0\xAF", 2);
        const auto handshake = makeHandshake(767, invalidUtf8, 25565, 1);
        const auto result = session.processPacket(handshake);
        check(result.error == JavaProtocolError::malformed_handshake,
            "invalid UTF-8 host string was not rejected");
    }
}

} // namespace

int main() {
    try {
        testStatusHandshakeAndPing();
        testLoginHandshakeOnlyIdentifiesLoginStart();
        testMalformedHandshakeAndUnsupportedStateCloseSession();
        std::cout << "Native protocol state tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native protocol state tests failed: " << error.what() << '\n';
        return 1;
    }
}
