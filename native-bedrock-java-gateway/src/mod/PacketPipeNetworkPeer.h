#pragma once

#include "mc/network/Compressibility.h"
#include "mc/network/NetworkPeer.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>

namespace native_java_gateway {

// A bounded packet mailbox for the BDS NetworkPeer boundary.
//
// Incoming payloads must already be translated into the Bedrock packet stream
// expected by NetworkConnection. Outgoing payloads are the corresponding
// Bedrock stream and still need Java protocol translation before TCP delivery.
// This class deliberately does not perform either protocol conversion.
class PacketPipeNetworkPeer final : public ::NetworkPeer {
public:
    struct OutboundPacket {
        std::string                data;
        ::NetworkPeer::Reliability reliability;
        ::Compressibility          compressibility;
    };

    static constexpr std::size_t MaxQueuedPackets = 256;
    static constexpr std::size_t MaxQueuedBytes   = 8 * 1024 * 1024;
    static constexpr std::size_t MaxPacketBytes   = 2 * 1024 * 1024;

    PacketPipeNetworkPeer() = default;
    ~PacketPipeNetworkPeer() override;

    PacketPipeNetworkPeer(PacketPipeNetworkPeer const&)            = delete;
    PacketPipeNetworkPeer& operator=(PacketPipeNetworkPeer const&) = delete;

    // Called by the Java-to-Bedrock decoder after it has produced a valid
    // Bedrock-side payload. Returns false when closed or when a queue limit
    // is exceeded; an overflow permanently marks this peer as broken.
    bool enqueueIncoming(
        std::string data,
        ::NetworkPeer::PacketRecvTimepoint receivedAt = std::chrono::steady_clock::now()
    );

    // Called by the Java transport/encoder to drain BDS-to-client payloads.
    std::optional<OutboundPacket> tryDequeueOutgoing();

    void close() noexcept;
    [[nodiscard]] bool isClosed() const noexcept;
    [[nodiscard]] bool isBroken() const noexcept;

    void sendPacket(
        std::string const& data,
        ::NetworkPeer::Reliability reliability,
        ::Compressibility compressible
    ) override;

    [[nodiscard]] ::NetworkPeer::NetworkStatus getNetworkStatus() const override;

    ::NetworkPeer::DataStatus _receivePacket(
        std::string& outData,
        ::NetworkPeer::PacketRecvTimepointPtr const& timepointPtr
    ) override;

    [[nodiscard]] bool isLocal() const override { return false; }
    [[nodiscard]] bool isEncrypted() const override { return false; }
    [[nodiscard]] bool isLan() const override { return false; }

private:
    struct InboundPacket {
        std::string data;
        ::NetworkPeer::PacketRecvTimepoint receivedAt;
    };

    mutable std::mutex         mMutex;
    std::deque<InboundPacket>   mIncoming;
    std::deque<OutboundPacket> mOutgoing;
    std::size_t                mIncomingBytes{0};
    std::size_t                mOutgoingBytes{0};
    std::uint64_t              mBytesReceived{0};
    std::uint64_t              mBytesSent{0};
    bool                       mClosed{false};
    bool                       mBroken{false};
};

} // namespace native_java_gateway
