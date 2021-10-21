#include "test_helpers.hpp"
#include <titanqueue/backpressure.hpp>
#include <thread>
#include <chrono>
#include <atomic>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(BoundedQueue, BasicPushPop) {
    BoundedQueue<int> q(10);
    q.push(1);
    q.push(2);
    q.push(3);
    TITAN_ASSERT_EQ(q.size(), 3u);

    TITAN_ASSERT_EQ(q.pop(), 1);
    TITAN_ASSERT_EQ(q.pop(), 2);
    TITAN_ASSERT_EQ(q.size(), 1u);
}

TITAN_TEST(BoundedQueue, BlockStrategy) {
    BoundedQueue<int> q(2, BackpressureStrategy::Block);
    q.push(1);
    q.push(2);
    // Queue is full, push should block

    std::atomic<bool> pushed{false};
    std::thread t([&] {
        q.push(3); // blocks
        pushed = true;
    });

    std::this_thread::sleep_for(milliseconds(20));
    TITAN_ASSERT_FALSE(pushed.load()); // still blocked

    q.pop(); // make space
    std::this_thread::sleep_for(milliseconds(20));
    TITAN_ASSERT_TRUE(pushed.load()); // unblocked

    t.join();
}

TITAN_TEST(BoundedQueue, DropOldest) {
    BoundedQueue<int> q(2, BackpressureStrategy::DropOldest);
    q.push(1);
    q.push(2);
    q.push(3); // should drop 1

    TITAN_ASSERT_EQ(q.size(), 2u);
    TITAN_ASSERT_EQ(q.pop(), 2);
    TITAN_ASSERT_EQ(q.pop(), 3);
}

TITAN_TEST(BoundedQueue, DropNewest) {
    BoundedQueue<int> q(2, BackpressureStrategy::DropNewest);
    q.push(1);
    q.push(2);
    bool accepted = q.push(3); // should drop 3

    TITAN_ASSERT_FALSE(accepted);
    TITAN_ASSERT_EQ(q.size(), 2u);
    TITAN_ASSERT_EQ(q.pop(), 1);
}

TITAN_TEST(BoundedQueue, RejectStrategy) {
    BoundedQueue<int> q(2, BackpressureStrategy::Reject);
    q.push(1);
    q.push(2);
    TITAN_ASSERT_THROWS(q.push(3), TitanError);
}

TITAN_TEST(BoundedQueue, TryPop) {
    BoundedQueue<int> q(10);
    int val;
    TITAN_ASSERT_FALSE(q.try_pop(val));

    q.push(42);
    TITAN_ASSERT_TRUE(q.try_pop(val));
    TITAN_ASSERT_EQ(val, 42);
}

TITAN_TEST(BoundedQueue, PushForTimeout) {
    BoundedQueue<int> q(1, BackpressureStrategy::Block);
    q.push(1);

    bool ok = q.push_for(2, milliseconds(20));
    TITAN_ASSERT_FALSE(ok);
}

TITAN_TEST(BoundedQueue, PopForTimeout) {
    BoundedQueue<int> q(10);
    int val;
    bool ok = q.pop_for(val, milliseconds(20));
    TITAN_ASSERT_FALSE(ok);
}

TITAN_TEST(BoundedQueue, Close) {
    BoundedQueue<int> q(10);
    q.push(1);
    q.close();

    TITAN_ASSERT_TRUE(q.is_closed());
    TITAN_ASSERT_FALSE(q.push(2)); // push fails after close

    // Can still pop existing items
    TITAN_ASSERT_EQ(q.pop(), 1);
}

TITAN_TEST(BoundedQueue, IsFull) {
    BoundedQueue<int> q(2);
    TITAN_ASSERT_FALSE(q.is_full());
    q.push(1);
    q.push(2);
    TITAN_ASSERT_TRUE(q.is_full());
}

TITAN_TEST(BoundedQueue, Stats) {
    BoundedQueue<int> q(2, BackpressureStrategy::DropNewest);
    q.push(1);
    q.push(2);
    q.push(3); // dropped
    q.pop();

    auto s = q.stats();
    TITAN_ASSERT_EQ(s.total_pushed, 2u);
    TITAN_ASSERT_EQ(s.total_popped, 1u);
    TITAN_ASSERT_EQ(s.total_dropped, 1u);
}

TITAN_TEST(BoundedQueue, ConcurrentProducerConsumer) {
    BoundedQueue<int> q(10, BackpressureStrategy::Block);
    std::atomic<int> sum{0};
    constexpr int N = 100;

    std::thread producer([&] {
        for (int i = 1; i <= N; ++i) q.push(i);
    });

    std::thread consumer([&] {
        for (int i = 0; i < N; ++i) {
            sum += q.pop();
        }
    });

    producer.join();
    consumer.join();

    TITAN_ASSERT_EQ(sum.load(), N * (N + 1) / 2);
}

TITAN_TEST(BoundedQueue, Capacity) {
    BoundedQueue<int> q(42);
    TITAN_ASSERT_EQ(q.capacity(), 42u);
}
