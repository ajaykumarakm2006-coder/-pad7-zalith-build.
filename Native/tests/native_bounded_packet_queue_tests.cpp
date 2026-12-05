#include "native/net/bounded_packet_queue.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using native::net::BoundedPacketQueue;
using native::net::QueuedPeerPacket;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

QueuedPeerPacket packet(std::string bytes, std::uint8_t reliability = 0U) {
    QueuedPeerPacket result;
    result.bytes = std::move(bytes);
    result.reliability = reliability;
    result.received_at = std::chrono::steady_clock::now();
    return result;
}

void testFifoAndMetadata() {
    BoundedPacketQueue queue;
    check(queue.tryPush(packet("first", 2U)), "failed to queue first packet");
    check(queue.tryPush(packet("second", 3U)), "failed to queue second packet");

    QueuedPeerPacket received;
    check(queue.tryPop(received), "first packet was not available");
    check(received.bytes == "first", "queue did not preserve FIFO ordering");
    check(received.reliability == 2U, "queue did not preserve packet metadata");
    check(received.received_at.time_since_epoch().count() > 0,
        "queue did not preserve receive timestamp");

    check(queue.tryPop(received), "second packet was not available");
    check(received.bytes == "second", "second packet was out of order");
    check(!queue.tryPop(received), "queue returned a packet after becoming empty");
}

void testPacketCountAndByteBudgets() {
    BoundedPacketQueue::Limits limits;
    limits.max_packets = 2U;
    limits.max_packet_bytes = 5U;
    limits.max_queued_bytes = 7U;
    BoundedPacketQueue queue(limits);

    check(queue.tryPush(packet("1234")), "failed to queue packet within byte budget");
    check(queue.tryPush(packet("567")), "failed to queue packet at exact byte budget");
    check(queue.queuedPackets() == 2U, "packet count accounting is incorrect");
    check(queue.queuedBytes() == 7U, "byte accounting is incorrect");
    check(!queue.tryPush(packet("x")), "queue exceeded its packet-count limit");

    QueuedPeerPacket received;
    check(queue.tryPop(received), "failed to free packet slot");
    check(received.bytes == "1234", "unexpected packet at queue head");
    check(queue.queuedBytes() == 3U, "byte budget did not shrink after dequeue");
    check(!queue.tryPush(packet("123456")), "queue accepted an oversized packet");
    check(queue.tryPush(packet("abcd")), "queue rejected packet that fits remaining byte budget");
    check(queue.queuedBytes() == 7U, "queue byte budget changed unexpectedly");
}

void testCloseDrainsWithoutAcceptingWrites() {
    BoundedPacketQueue queue;
    check(queue.tryPush(packet("pending")), "failed to queue pending packet");
    queue.close();

    check(queue.isClosed(), "queue did not enter closed state");
    check(!queue.tryPush(packet("late")), "closed queue accepted a new packet");

    QueuedPeerPacket received;
    check(queue.tryPop(received), "graceful close discarded queued packet");
    check(received.bytes == "pending", "graceful close changed queued payload");
    check(!queue.tryPop(received), "queue returned data after draining");
}

void testFatalCloseDiscardsPendingData() {
    BoundedPacketQueue queue;
    check(queue.tryPush(packet("discard-me")), "failed to queue test packet");
    queue.close(true);

    QueuedPeerPacket received;
    check(queue.isClosed(), "fatal close did not mark queue closed");
    check(queue.queuedPackets() == 0U && queue.queuedBytes() == 0U,
        "fatal close retained queued memory");
    check(!queue.tryPop(received), "fatal close exposed discarded data");
}

void testConcurrentProducersStayWithinBudget() {
    BoundedPacketQueue::Limits limits;
    limits.max_packets = 32U;
    limits.max_packet_bytes = 64U;
    limits.max_queued_bytes = 1024U;
    BoundedPacketQueue queue(limits);

    std::vector<std::thread> producers;
    for (unsigned int producer = 0U; producer < 6U; ++producer) {
        producers.emplace_back([&queue, producer] {
            for (unsigned int i = 0U; i < 100U; ++i) {
                (void)queue.tryPush(packet(
                    std::to_string(producer) + ":" + std::to_string(i) + std::string(24U, 'x')
                ));
            }
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }

    check(queue.queuedPackets() <= limits.max_packets,
        "concurrent producers exceeded packet-count limit");
    check(queue.queuedBytes() <= limits.max_queued_bytes,
        "concurrent producers exceeded byte limit");
}

} // namespace

int main() {
    try {
        testFifoAndMetadata();
        testPacketCountAndByteBudgets();
        testCloseDrainsWithoutAcceptingWrites();
        testFatalCloseDiscardsPendingData();
        testConcurrentProducersStayWithinBudget();
        std::cout << "Native bounded peer queue tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native bounded peer queue tests failed: " << error.what() << '\n';
        return 1;
    }
}
