#include "mod/NetworkPeerRegistrationProbe.h"

#include "ll/api/mod/NativeMod.h"
#include "mod/PacketPipeNetworkPeer.h"

#include <chrono>
#include <string>

namespace native_java_gateway {

bool runNetworkPeerRegistrationProbe(ll::mod::NativeMod& mod) {
    // This is deliberately a transport-boundary smoke test, not a fabricated
    // NetworkSystem connection. A valid NetworkIdentifier requires BDS-owned
    // NetherNet identity state; constructing one from a mod DLL can introduce
    // unresolved/non-exported engine symbols and is not safe to fake.
    PacketPipeNetworkPeer peer;

    constexpr char inboundPayload[] = "java-gateway-probe";
    const auto receivedAt = std::chrono::steady_clock::now();
    if (!peer.enqueueIncoming(std::string(inboundPayload), receivedAt)) {
        mod.getLogger().error("PacketPipe probe failed: could not enqueue inbound test payload");
        return false;
    }

    std::string received;
    ::NetworkPeer::PacketRecvTimepointPtr timestamp =
        std::make_shared<::NetworkPeer::PacketRecvTimepoint>(receivedAt);
    const auto receiveStatus = peer._receivePacket(received, timestamp);
    if (receiveStatus != ::NetworkPeer::DataStatus::HasData || received != inboundPayload) {
        mod.getLogger().error("PacketPipe probe failed: inbound payload did not round-trip");
        return false;
    }

    peer.sendPacket(
        std::string("bds-to-java-probe"),
        static_cast<::NetworkPeer::Reliability>(0),
        static_cast<::Compressibility>(0)
    );
    auto outbound = peer.tryDequeueOutgoing();
    if (!outbound || outbound->data != "bds-to-java-probe") {
        mod.getLogger().error("PacketPipe probe failed: outbound payload did not round-trip");
        return false;
    }

    peer.close();
    if (!peer.isClosed()) {
        mod.getLogger().error("PacketPipe probe failed: close state was not retained");
        return false;
    }

    mod.getLogger().info(
        "PacketPipe probe passed: bounded inbound/outbound queues and close state verified"
    );
    return true;
}

} // namespace native_java_gateway
