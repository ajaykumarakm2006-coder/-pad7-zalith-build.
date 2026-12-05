#include "JavaTranslationPeer.h"

#include <utility>

namespace native_java_gateway {

JavaTranslationPeer::JavaTranslationPeer() : JavaTranslationPeer(Limits{}) {}

JavaTranslationPeer::JavaTranslationPeer(Limits limits)
    : mInbound(limits.inbound), mOutbound(limits.outbound) {}

JavaTranslationPeer::~JavaTranslationPeer() {
    fail();
}

bool JavaTranslationPeer::enqueueBedrockPacket(
    std::string packet,
    PacketRecvTimepoint receivedAt
) {
    {
        std::lock_guard lock(mStateMutex);
        if (mClosed || mFailed) {
            return false;
        }
    }

    native::net::QueuedPeerPacket queued;
    queued.bytes = std::move(packet);
    queued.received_at = receivedAt;
    if (!mInbound.tryPush(std::move(queued))) {
        fail();
        return false;
    }
    return true;
}

bool JavaTranslationPeer::tryPopOutbound(native::net::QueuedPeerPacket& packet) {
    return mOutbound.tryPop(packet);
}

void JavaTranslationPeer::completeOutboundFlush() {
    std::deque<std::function<void()>> callbacks;
    {
        std::lock_guard lock(mFlushMutex);
        callbacks.swap(mFlushCallbacks);
    }

    for (auto& callback : callbacks) {
        if (callback) {
            callback();
        }
    }
}

void JavaTranslationPeer::close() noexcept {
    {
        std::lock_guard lock(mStateMutex);
        if (mClosed) {
            return;
        }
        mClosed = true;
    }
    mInbound.close(false);
    mOutbound.close(false);
}

void JavaTranslationPeer::fail() noexcept {
    {
        std::lock_guard lock(mStateMutex);
        mClosed = true;
        mFailed = true;
    }
    mInbound.close(true);
    mOutbound.close(true);
    completeOutboundFlush();
}

bool JavaTranslationPeer::isClosed() const noexcept {
    std::lock_guard lock(mStateMutex);
    return mClosed;
}

void JavaTranslationPeer::sendPacket(
    std::string const& data,
    NetworkPeer::Reliability reliability,
    Compressibility compressible
) {
    {
        std::lock_guard lock(mStateMutex);
        if (mClosed || mFailed) {
            return;
        }
    }

    native::net::QueuedPeerPacket queued;
    queued.bytes = data;
    queued.reliability = static_cast<std::uint8_t>(reliability);
    queued.compressibility = static_cast<std::uint8_t>(compressible);
    queued.received_at = std::chrono::steady_clock::now();

    if (!mOutbound.tryPush(std::move(queued))) {
        fail();
    }
}

NetworkPeer::NetworkStatus JavaTranslationPeer::getNetworkStatus() const {
    // The peer has no independent latency/loss telemetry yet. Zero-initialize
    // the SDK status rather than inventing measurements.
    return {};
}

void JavaTranslationPeer::update() {
    // TCP transport progress is driven by the Native I/O loop.
}

void JavaTranslationPeer::flush(std::function<void()>&& callback) {
    if (!callback) {
        return;
    }

    bool runImmediately = false;
    {
        std::lock_guard stateLock(mStateMutex);
        if (mClosed || mFailed) {
            runImmediately = true;
        } else {
            std::lock_guard flushLock(mFlushMutex);
            mFlushCallbacks.push_back(std::move(callback));
        }
    }

    if (runImmediately && callback) {
        callback();
    }
}

bool JavaTranslationPeer::isLocal() const {
    return false;
}

bool JavaTranslationPeer::isEncrypted() const {
    // Encryption is a responsibility of the protocol/session layers, not this
    // byte-queue adapter.
    return false;
}

bool JavaTranslationPeer::isLan() const {
    return false;
}

NetworkPeer::DataStatus JavaTranslationPeer::_receivePacket(
    std::string& outData,
    PacketRecvTimepointPtr const& timepointPtr
) {
    native::net::QueuedPeerPacket packet;
    if (mInbound.tryPop(packet)) {
        outData = std::move(packet.bytes);
        if (timepointPtr) {
            *timepointPtr = packet.received_at;
        }
        return NetworkPeer::DataStatus::HasData;
    }

    if (isClosed()) {
        return NetworkPeer::DataStatus::BrokenData;
    }
    return NetworkPeer::DataStatus::NoData;
}

} // namespace native_java_gateway
