#include "mod/PacketPipeNetworkPeer.h"

#include <chrono>
#include <utility>

namespace native_java_gateway {

PacketPipeNetworkPeer::~PacketPipeNetworkPeer() { close(); }

bool PacketPipeNetworkPeer::enqueueIncoming(
    std::string data,
    ::NetworkPeer::PacketRecvTimepoint receivedAt
) {
    if (data.empty() || data.size() > MaxPacketBytes) {
        std::lock_guard lock(mMutex);
        mBroken = true;
        return false;
    }

    std::lock_guard lock(mMutex);
    if (mClosed || mBroken) {
        return false;
    }

    if (mIncoming.size() >= MaxQueuedPackets || data.size() > MaxQueuedBytes - mIncomingBytes) {
        mBroken = true;
        return false;
    }

    mIncomingBytes += data.size();
    mBytesReceived += data.size();
    mIncoming.push_back(InboundPacket{std::move(data), receivedAt});
    return true;
}

std::optional<PacketPipeNetworkPeer::OutboundPacket> PacketPipeNetworkPeer::tryDequeueOutgoing() {
    std::lock_guard lock(mMutex);
    if (mOutgoing.empty()) {
        return std::nullopt;
    }

    auto packet = std::move(mOutgoing.front());
    mOutgoing.pop_front();
    mOutgoingBytes -= packet.data.size();
    mBytesSent += packet.data.size();
    return packet;
}

void PacketPipeNetworkPeer::close() noexcept {
    std::lock_guard lock(mMutex);
    mClosed = true;
}

bool PacketPipeNetworkPeer::isClosed() const noexcept {
    std::lock_guard lock(mMutex);
    return mClosed;
}

bool PacketPipeNetworkPeer::isBroken() const noexcept {
    std::lock_guard lock(mMutex);
    return mBroken;
}

void PacketPipeNetworkPeer::sendPacket(
    std::string const& data,
    ::NetworkPeer::Reliability reliability,
    ::Compressibility compressible
) {
    if (data.empty() || data.size() > MaxPacketBytes) {
        std::lock_guard lock(mMutex);
        mBroken = true;
        return;
    }

    std::lock_guard lock(mMutex);
    if (mClosed || mBroken) {
        return;
    }

    if (mOutgoing.size() >= MaxQueuedPackets || data.size() > MaxQueuedBytes - mOutgoingBytes) {
        mBroken = true;
        return;
    }

    mOutgoingBytes += data.size();
    mOutgoing.push_back(OutboundPacket{data, reliability, compressible});
}

::NetworkPeer::NetworkStatus PacketPipeNetworkPeer::getNetworkStatus() const {
    std::lock_guard lock(mMutex);

    ::NetworkPeer::NetworkStatus status{};
    status.mLoad                   = ::NetworkPeer::NetworkLoad::Unrestricted;
    status.mCurrentPing            = std::chrono::milliseconds{0};
    status.mAveragePing            = std::chrono::milliseconds{0};
    status.mApproximateMaxBps      = 1'000'000;
    status.mCurrentPacketLoss      = 0.0F;
    status.mAveragePacketLoss      = 0.0F;
    status.mTotalBytesReceived     = mBytesReceived;
    status.mTotalBytesSent         = mBytesSent;
    status.mCurrentBytesSendBuffer = static_cast<std::uint64_t>(mOutgoingBytes);
    status.mICEState               = 0;
    status.mUsingRelays            = false;
    return status;
}

::NetworkPeer::DataStatus PacketPipeNetworkPeer::_receivePacket(
    std::string& outData,
    ::NetworkPeer::PacketRecvTimepointPtr const& timepointPtr
) {
    std::lock_guard lock(mMutex);

    if (mIncoming.empty()) {
        return (mClosed || mBroken) ? ::NetworkPeer::DataStatus::BrokenData
                                    : ::NetworkPeer::DataStatus::NoData;
    }

    auto packet = std::move(mIncoming.front());
    mIncoming.pop_front();
    mIncomingBytes -= packet.data.size();

    outData = std::move(packet.data);
    if (timepointPtr) {
        *timepointPtr = packet.receivedAt;
    }
    return ::NetworkPeer::DataStatus::HasData;
}

} // namespace native_java_gateway
