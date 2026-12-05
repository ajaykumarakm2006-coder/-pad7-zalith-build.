#pragma once

#include "native/net/bounded_packet_queue.hpp"

#include "mc/network/NetworkPeer.h"

#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

namespace native_java_gateway {

// This is the BDS-facing packet handoff primitive. It deliberately does not
// parse Java or Bedrock packet schemas: the translator must produce valid
// Bedrock packet payloads before enqueueBedrockPacket() is called.
class JavaTranslationPeer final : public NetworkPeer {
public:
    struct Limits {
        native::net::BoundedPacketQueue::Limits inbound{};
        native::net::BoundedPacketQueue::Limits outbound{};
    };

    JavaTranslationPeer();
    explicit JavaTranslationPeer(Limits limits);
    ~JavaTranslationPeer() override;

    JavaTranslationPeer(JavaTranslationPeer const&) = delete;
    JavaTranslationPeer& operator=(JavaTranslationPeer const&) = delete;

    // Called by the Java->Bedrock translator. The timestamp is preserved for
    // BDS's receive path and queue memory remains bounded.
    [[nodiscard]] bool enqueueBedrockPacket(
        std::string packet,
        PacketRecvTimepoint receivedAt = std::chrono::steady_clock::now()
    );

    // Drained by the Bedrock->Java translator. The metadata preserves BDS's
    // requested reliability/compressibility policy for the Java transport.
    [[nodiscard]] bool tryPopOutbound(native::net::QueuedPeerPacket& packet);

    // Call only after the Java transport has drained all outbound packets that
    // preceded BDS's flush marker.
    void completeOutboundFlush();

    // Graceful close prevents new packet ingress while allowing queued packets
    // to drain. Fatal failures discard pending packets.
    void close() noexcept;
    void fail() noexcept;

    [[nodiscard]] bool isClosed() const noexcept;

    void sendPacket(
        std::string const& data,
        NetworkPeer::Reliability reliability,
        Compressibility compressible
    ) override;

    [[nodiscard]] NetworkPeer::NetworkStatus getNetworkStatus() const override;
    void update() override;
    void flush(std::function<void()>&& callback) override;
    [[nodiscard]] bool isLocal() const override;
    [[nodiscard]] bool isEncrypted() const override;
    [[nodiscard]] bool isLan() const override;

    [[nodiscard]] NetworkPeer::DataStatus _receivePacket(
        std::string& outData,
        PacketRecvTimepointPtr const& timepointPtr
    ) override;

private:
    native::net::BoundedPacketQueue mInbound;
    native::net::BoundedPacketQueue mOutbound;
    mutable std::mutex mFlushMutex;
    std::deque<std::function<void()>> mFlushCallbacks;
    bool mClosed{false};
    bool mFailed{false};
    mutable std::mutex mStateMutex;
};

} // namespace native_java_gateway
