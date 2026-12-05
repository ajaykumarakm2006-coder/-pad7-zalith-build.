#include "mod/PacketPipeSmokeTest.h"

#include "ll/api/mod/NativeMod.h"
#include "mod/PacketPipeNetworkPeer.h"

#include <chrono>
#include <memory>
#include <string>

namespace native_java_gateway {

bool runPacketPipeSmokeTest(ll::mod::NativeMod& mod) {
    PacketPipeNetworkPeer peer;

    constexpr char inboundPayload[] = "java-gateway-probe";
    const auto receivedAt = std::chrono::steady_clock::now();
    if (!peer.enqueueIncoming(std::string(inboundPayload), receivedAt)) {
        mod.getLogger().error("PacketPipe smoke test failed: could not enqueue inbound payload");
        return false;
    }

    std::string received;
    ::NetworkPeer::PacketRecvTimepointPtr timestamp =
        std::make_shared<::NetworkPeer::PacketRecvTimepoint>(receivedAt);
    const auto receiveStatus = peer._receivePacket(received, timestamp);
    if (receiveStatus != ::NetworkPeer::DataStatus::HasData || received != inboundPayload
        || !timestamp || *timestamp != receivedAt) {
        mod.getLogger().error("PacketPipe smoke test failed: inbound payload/timestamp did not round-trip");
        return false;
    }

    constexpr auto reliability = static_cast<::NetworkPeer::Reliability>(0);
    constexpr auto compressibility = static_cast<::Compressibility>(0);
    peer.sendPacket("bds-to-java-probe", reliability, compressibility);
    auto outbound = peer.tryDequeueOutgoing();
    if (!outbound || outbound->data != "bds-to-java-probe"
        || outbound->reliability != reliability
        || outbound->compressibility != compressibility) {
        mod.getLogger().error("PacketPipe smoke test failed: outbound payload metadata did not round-trip");
        return false;
    }

    peer.close();
    if (!peer.isClosed() || peer.enqueueIncoming("after-close")) {
        mod.getLogger().error("PacketPipe smoke test failed: close state was not enforced");
        return false;
    }

    PacketPipeNetworkPeer bounded;
    std::string maxPacket(PacketPipeNetworkPeer::MaxPacketBytes, 'x');
    for (int i = 0; i < 4; ++i) {
        if (!bounded.enqueueIncoming(maxPacket)) {
            mod.getLogger().error("PacketPipe smoke test failed: queue rejected a packet below byte cap");
            return false;
        }
    }
    if (bounded.enqueueIncoming("overflow") || !bounded.isBroken()) {
        mod.getLogger().error("PacketPipe smoke test failed: inbound byte cap was not enforced");
        return false;
    }

    mod.getLogger().info(
        "PacketPipe smoke test passed: inbound/outbound metadata, timestamp, close state, and byte cap verified"
    );
    return true;
}

} // namespace native_java_gateway
