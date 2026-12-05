#include "native/net/bounded_packet_queue.hpp"

namespace native::net {

BoundedPacketQueue::BoundedPacketQueue(Limits limits) noexcept
    : mLimits(limits) {}

bool BoundedPacketQueue::tryPush(QueuedPeerPacket packet) {
    const std::size_t packetBytes = packet.bytes.size();
    if (packetBytes == 0U ||
        packetBytes > mLimits.max_packet_bytes ||
        mLimits.max_packets == 0U ||
        packetBytes > mLimits.max_queued_bytes) {
        return false;
    }

    std::lock_guard lock(mMutex);
    if (mClosed ||
        mPackets.size() >= mLimits.max_packets ||
        packetBytes > (mLimits.max_queued_bytes - mQueuedBytes)) {
        return false;
    }

    // Update accounting only after insertion succeeds; if allocation throws,
    // the queue's retained-byte counter remains consistent.
    mPackets.push_back(std::move(packet));
    mQueuedBytes += packetBytes;
    return true;
}

bool BoundedPacketQueue::tryPop(QueuedPeerPacket& packet) {
    std::lock_guard lock(mMutex);
    if (mPackets.empty()) {
        return false;
    }

    packet = std::move(mPackets.front());
    mPackets.pop_front();
    mQueuedBytes -= packet.bytes.size();
    return true;
}

void BoundedPacketQueue::close(bool discardPending) noexcept {
    std::lock_guard lock(mMutex);
    mClosed = true;
    if (discardPending) {
        clearLocked();
    }
}

bool BoundedPacketQueue::isClosed() const noexcept {
    std::lock_guard lock(mMutex);
    return mClosed;
}

std::size_t BoundedPacketQueue::queuedPackets() const noexcept {
    std::lock_guard lock(mMutex);
    return mPackets.size();
}

std::size_t BoundedPacketQueue::queuedBytes() const noexcept {
    std::lock_guard lock(mMutex);
    return mQueuedBytes;
}

void BoundedPacketQueue::clearLocked() noexcept {
    mPackets.clear();
    mQueuedBytes = 0U;
}

} // namespace native::net
