#pragma once

namespace ll::mod {
class NativeMod;
}

namespace native_java_gateway {

// Test-only in-memory smoke test for PacketPipeNetworkPeer. This does not
// register a NetworkSystem connection, authenticate a client, or create a player.
bool runPacketPipeSmokeTest(ll::mod::NativeMod& mod);

} // namespace native_java_gateway
