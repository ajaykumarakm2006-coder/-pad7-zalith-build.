#pragma once

namespace ll::mod {
class NativeMod;
}

namespace native_java_gateway {

// Test-only probe: exercise BDS NetworkSystem's normal incoming-connection
// path with a synthetic loopback identity and immediately request cleanup.
// It does not construct a player, authenticate a session, or translate packets.
bool runNetworkPeerRegistrationProbe(ll::mod::NativeMod& mod);

} // namespace native_java_gateway
