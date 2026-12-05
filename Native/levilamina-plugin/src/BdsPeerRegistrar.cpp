#include "BdsPeerRegistrar.h"

#include "ll/api/service/Bedrock.h"

#include "mc/network/NetworkSystem.h"
#include "mc/server/ServerInstance.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace native_java_gateway {
namespace {

[[nodiscard]] NetworkIdentifier makeSyntheticIdentifier() {
    static std::atomic<std::uint64_t> sequence{1U};
    const auto serial = sequence.fetch_add(1U, std::memory_order_relaxed);
    const auto ticks = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()
    );

    // The "NATI" high word labels Native-owned connection IDs. The low word
    // combines a process-local monotonic counter and clock ticks so IDs remain
    // distinct across ordinary reconnects and module reloads.
    constexpr std::uint64_t prefix = 0x4E41544900000000ULL;
    const std::uint64_t uniqueGuid = prefix | ((ticks + serial) & 0xFFFFFFFFULL);

    NetworkIdentifier identifier{};
    identifier.mGuid = RakNet::RakNetGUID(uniqueGuid, 0U);
    identifier.mType = NetworkIdentifier::Type::RakNet;
    return identifier;
}

void report(
    BdsPeerRegistrar::Completion const& completion,
    BdsPeerRegistrationResult result
) noexcept {
    if (!completion) {
        return;
    }
    try {
        completion(std::move(result));
    } catch (...) {
        // Never let a caller callback unwind through BDS's server thread.
    }
}

} // namespace

bool BdsPeerRegistrar::schedule(
    std::shared_ptr<JavaTranslationPeer> peer,
    Completion completion,
    std::string& error
) {
    if (!peer) {
        error = "Cannot register a null Native peer";
        return false;
    }

    auto serverInstance = ll::service::bedrock::getServerInstance();
    if (!serverInstance) {
        error = "BDS ServerInstance is not available";
        return false;
    }

    try {
        serverInstance->queueForServerThread(
            [peer = std::move(peer), completion = std::move(completion)]() mutable {
                auto networkSystem = ll::service::bedrock::getNetworkSystem();
                if (!networkSystem) {
                    peer->fail();
                    report(completion, BdsPeerRegistrationResult{
                        .accepted = false,
                        .identifier = std::nullopt,
                        .error = "BDS NetworkSystem is not available on the server thread"
                    });
                    return;
                }

                auto identifier = makeSyntheticIdentifier();
                std::shared_ptr<NetworkPeer> enginePeer = peer;

                // This deliberately uses the public virtual callback rather
                // than private NetworkConnection constructors or guessed
                // engine symbols. BDS remains responsible for its own login
                // and authentication checks after accepting the peer.
                const bool accepted = networkSystem->onNewIncomingConnection(
                    identifier,
                    std::move(enginePeer),
                    std::nullopt
                );

                if (!accepted) {
                    peer->fail();
                    report(completion, BdsPeerRegistrationResult{
                        .accepted = false,
                        .identifier = std::nullopt,
                        .error = "BDS rejected the synthetic NetworkPeer"
                    });
                    return;
                }

                report(completion, BdsPeerRegistrationResult{
                    .accepted = true,
                    .identifier = identifier,
                    .error = {}
                });
            }
        );
    } catch (std::exception const& exception) {
        error = std::string("Unable to queue peer registration on BDS server thread: ") +
            exception.what();
        return false;
    } catch (...) {
        error = "Unable to queue peer registration on BDS server thread";
        return false;
    }

    error.clear();
    return true;
}

} // namespace native_java_gateway
