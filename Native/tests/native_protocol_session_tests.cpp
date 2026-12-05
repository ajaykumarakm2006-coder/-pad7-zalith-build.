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

void testLoginHandshakeParsesUntrustedLoginIdentity() {
    JavaProtocolSession session;
    const auto handshake = makeHandshake(767, "test.example", 25565,
        static_cast<std::int32_t>(JavaNextState::login));
    const auto result = session.processPacket(handshake);
    check(result.ok(), "valid login handshake was rejected");
    check(session.state() == JavaProtocolState::login, "session did not enter login state");

    // Java 26.3 Login Start: String(16) username followed by a raw UUID.
    const std::string username = "Test_User";
    std::vector<std::uint8_t> loginStart{0x00U};
    appendVarInt(loginStart, static_cast<std::int32_t>(username.size()));
    loginStart.insert(loginStart.end(), username.begin(), username.end());
    for (std::uint8_t value = 0U; value < 16U; ++value) {
        loginStart.push_back(value);
    }
    const auto login = session.processPacket(loginStart);
    check(login.ok() && login.event == JavaProtocolEvent::login_start,
        "valid Login Start packet was not parsed");
    check(login.login_username == username, "Login Start username parsed incorrectly");
    check(login.login_uuid.front() == 0U && login.login_uuid.back() == 15U,
        "Login Start UUID parsed incorrectly");
    check(session.state() == JavaProtocolState::login_start_received,
        "session did not record Login Start");

    // Parsing a username and UUID does not authenticate either field.
    check(login.login_username == "Test_User", "untrusted username should remain as supplied");
}


void testMalformedLoginStartIsRejected() {
    const auto handshake = makeHandshake(777, "localhost", 25565,
        static_cast<std::int32_t>(JavaNextState::login));

    {
        JavaProtocolSession session;
        check(session.processPacket(handshake).ok(), "login handshake setup failed");
        // UUID is short by one byte.
        std::vector<std::uint8_t> loginStart{0x00U, 0x01U, 0x41U};
        loginStart.insert(loginStart.end(), 15U, 0x00U);
        const auto result = session.processPacket(loginStart);
        check(result.error == JavaProtocolError::malformed_login_start,
            "truncated Login Start UUID was accepted");
        check(session.state() == JavaProtocolState::closed,
            "truncated Login Start did not close session");
    }

    {
        JavaProtocolSession session;
        check(session.processPacket(handshake).ok(), "login handshake setup failed");
        // Username is over the 16-codepoint protocol limit.
        const std::string username = "12345678901234567";
        std::vector<std::uint8_t> loginStart{0x00U};
        appendVarInt(loginStart, static_cast<std::int32_t>(username.size()));
        loginStart.insert(loginStart.end(), username.begin(), username.end());
        loginStart.insert(loginStart.end(), 16U, 0x00U);
        const auto result = session.processPacket(loginStart);
        check(result.error == JavaProtocolError::malformed_login_start,
            "overlong Login Start username was accepted");
    }

    {
        JavaProtocolSession session;
        check(session.processPacket(handshake).ok(), "login handshake setup failed");
        // Invalid UTF-8 username encoding.
        const std::vector<std::uint8_t> loginStart{
            0x00U, 0x02U, 0xC0U, 0xAFU,
            0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U,
            0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U
        };
        const auto result = session.processPacket(loginStart);
        check(result.error == JavaProtocolError::malformed_login_start,
            "invalid UTF-8 Login Start username was accepted");
    }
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
        testLoginHandshakeParsesUntrustedLoginIdentity();
        testMalformedLoginStartIsRejected();
        testMalformedHandshakeAndUnsupportedStateCloseSession();
        std::cout << "Native protocol state tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native protocol state tests failed: " << error.what() << '\n';
        return 1;
    }
}
