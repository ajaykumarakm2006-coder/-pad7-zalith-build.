#include "mod/NetworkRegistrationSmokeTest.h"

#include "ll/api/service/Bedrock.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/NetworkSystem.h"
#include "mod/PacketPipeNetworkPeer.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace native_java_gateway {
namespace {

std::uint64_t makeSmokeTestGuid() {
    static std::atomic<std::uint64_t> sequence{1};
    const auto clockPart = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()
    );
    return 0x4A32420000000000ULL | ((clockPart ^ sequence.fetch_add(1)) & 0x0000FFFFFFFFFFFFULL);
}

} // namespace

bool runNetworkRegistrationSmokeTest(ll::mod::NativeMod& mod) {
    auto networkSystem = ll::service::bedrock::getNetworkSystem(false);
    if (!networkSystem) {
        mod.getLogger().error(
            "BDS NetworkSystem is not available during the gateway registration smoke test"
        );
        return false;
    }

    ::NetworkIdentifier id{};
    id.mType = ::NetworkIdentifier::Type::RakNet;
    id.mGuid = ::RakNet::RakNetGUID(makeSmokeTestGuid(), 0);

    auto peer = std::make_shared<PacketPipeNetworkPeer>();
    std::shared_ptr<::NetworkPeer> basePeer = peer;

    const bool accepted = networkSystem->onNewIncomingConnection(
        id,
        std::move(basePeer),
        std::nullopt
    );
    if (!accepted) {
        peer->close();
        mod.getLogger().error("BDS NetworkSystem rejected the temporary gateway peer");
        return false;
    }

    const bool registered = networkSystem->getConnectionFromId(id) != nullptr;
    peer->close();

    if (!registered) {
        mod.getLogger().error(
            "BDS accepted the gateway peer callback but no NetworkConnection was registered"
        );
        return false;
    }

    mod.getLogger().info(
        "BDS NetworkSystem accepted and registered the temporary gateway peer; "
        "the peer is now closed before any Bedrock login or player creation"
    );
    return true;
}

} // namespace native_java_gateway
