#include <winsock2.h>

#include "mod/NetworkPeerRegistrationProbe.h"

#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/deps/certificates/WebKey.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/NetworkSystem.h"
#include "mod/PacketPipeNetworkPeer.h"

#include <cstring>
#include <memory>
#include <optional>
#include <utility>

namespace native_java_gateway {

bool runNetworkPeerRegistrationProbe(ll::mod::NativeMod& mod) {
    auto network = ll::service::getNetworkSystem();
    if (!network) {
        mod.getLogger().warn("NetworkPeer probe skipped: server NetworkSystem is unavailable");
        return false;
    }

    // Copy BDS's canonical invalid identifier so we do not invoke the
    // non-exported NetherNet::NetworkID default constructor from this DLL.
    // Address identities store a native sockaddr in NetworkIdentifier::mSock.
    // Keep this synthetic endpoint on loopback and reserve a non-listening port.
    ::NetworkIdentifier identifier = ::NetworkIdentifier::INVALID_ID();
    sockaddr_in address{};
    address.sin_family      = AF_INET;
    address.sin_port        = htons(25979);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    auto& storage = identifier.mSock.as<sockaddr_storage>();
    std::memset(&storage, 0, sizeof(storage));
    std::memcpy(&storage, &address, sizeof(address));
    identifier.mType = ::NetworkIdentifier::Type::Address;

    if (network->getConnectionFromId(identifier) != nullptr) {
        mod.getLogger().warn("NetworkPeer probe skipped: synthetic identifier is already registered");
        return false;
    }

    auto peer = std::make_shared<PacketPipeNetworkPeer>();
    auto peerControl = peer;
    bool accepted = false;
    try {
        accepted = network->onNewIncomingConnection(identifier, std::move(peer), std::nullopt);
    } catch (std::exception const& error) {
        mod.getLogger().error("NetworkPeer probe threw while registering: {}", error.what());
        return false;
    } catch (...) {
        mod.getLogger().error("NetworkPeer probe threw an unknown exception while registering");
        return false;
    }

    if (!accepted) {
        mod.getLogger().warn("NetworkPeer probe: BDS rejected the synthetic incoming connection");
        return false;
    }

    const bool recorded = network->getConnectionFromId(identifier) != nullptr;
    mod.getLogger().info(
        "NetworkPeer probe: BDS accepted synthetic connection; connection record present={}",
        recorded
    );

    // The synthetic peer has no protocol/authentication data. Mark the peer
    // broken; BDS observes BrokenData from _receivePacket() and retires the
    // transport through its normal network update path.
    peerControl->close();
    mod.getLogger().info(
        "NetworkPeer probe: synthetic peer closed; BDS cleanup will follow its normal receive loop"
    );

    return recorded;
}

} // namespace native_java_gateway
