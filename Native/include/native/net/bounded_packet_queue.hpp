#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

namespace native::net {

struct QueuedPeerPacket {
    std::string bytes;
    std::uint8_t reliability{0U};
    std::uint8_t compressibility{0U};
    std::chrono::steady_clock::time_point received_at{};
};

// A FIFO packet queue with independent packet-count, per-packet, and total
// retained-byte limits. Closing stops new writes but can leave queued packets
// available to drain; discard_pending is reserved for fatal transport errors.
class BoundedPacketQueue final {
public:
    struct Limits {
        std::size_t max_packets{256U};
        std::size_t max_packet_bytes{1024U * 1024U};
        std::size_t max_queued_bytes{512U * 1024U};
    };

    BoundedPacketQueue() = default;
    explicit BoundedPacketQueue(Limits limits) noexcept;

    BoundedPacketQueue(BoundedPacketQueue const&) = delete;
    BoundedPacketQueue& operator=(BoundedPacketQueue const&) = delete;

    [[nodiscard]] bool tryPush(QueuedPeerPacket packet);
    [[nodiscard]] bool tryPop(QueuedPeerPacket& packet);

    void close(bool discard_pending = false) noexcept;

    [[nodiscard]] bool isClosed() const noexcept;
    [[nodiscard]] std::size_t queuedPackets() const noexcept;
    [[nodiscard]] std::size_t queuedBytes() const noexcept;
    [[nodiscard]] Limits limits() const noexcept { return mLimits; }

private:
    void clearLocked() noexcept;

    Limits mLimits;
    mutable std::mutex mMutex;
    std::deque<QueuedPeerPacket> mPackets;
    std::size_t mQueuedBytes{0U};
    bool mClosed{false};
};

} // namespace native::net
