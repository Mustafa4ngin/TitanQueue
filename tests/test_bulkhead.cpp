#include "test_helpers.hpp"
#include <titanqueue/bulkhead.hpp>
#include <thread>
#include <atomic>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Bulkhead, CreatePartition) {
    Bulkhead bh;
    bh.create_partition("db", 5);
    TITAN_ASSERT_TRUE(bh.has_partition("db"));
    TITAN_ASSERT_EQ(bh.partition_count(), 1u);
    TITAN_ASSERT_EQ(bh.max_concurrent("db"), 5u);
}

TITAN_TEST(Bulkhead, TryAcquire) {
    Bulkhead bh;
    bh.create_partition("api", 2);

    TITAN_ASSERT_TRUE(bh.try_acquire("api"));
    TITAN_ASSERT_TRUE(bh.try_acquire("api"));
    TITAN_ASSERT_FALSE(bh.try_acquire("api")); // full

    TITAN_ASSERT_EQ(bh.current_usage("api"), 2u);
    TITAN_ASSERT_EQ(bh.available("api"), 0u);
}

TITAN_TEST(Bulkhead, Release) {
    Bulkhead bh;
    bh.create_partition("api", 1);

    bh.try_acquire("api");
    TITAN_ASSERT_FALSE(bh.try_acquire("api"));

    bh.release("api");
    TITAN_ASSERT_TRUE(bh.try_acquire("api"));
}

TITAN_TEST(Bulkhead, AcquireBlocking) {
    Bulkhead bh;
    bh.create_partition("worker", 1);
    bh.try_acquire("worker");

    std::atomic<bool> acquired{false};
    std::thread t([&] {
        bh.acquire("worker"); // blocks
        acquired = true;
        bh.release("worker");
    });

    std::this_thread::sleep_for(milliseconds(20));
    TITAN_ASSERT_FALSE(acquired.load());

    bh.release("worker"); // unblock
    std::this_thread::sleep_for(milliseconds(20));
    TITAN_ASSERT_TRUE(acquired.load());

    t.join();
}

TITAN_TEST(Bulkhead, AcquireForTimeout) {
    Bulkhead bh;
    bh.create_partition("slow", 1);
    bh.try_acquire("slow");

    bool got = bh.acquire_for("slow", milliseconds(20));
    TITAN_ASSERT_FALSE(got);

    bh.release("slow");
}

TITAN_TEST(Bulkhead, MultiplePartitions) {
    Bulkhead bh;
    bh.create_partition("db", 3);
    bh.create_partition("api", 5);
    bh.create_partition("file", 1);

    TITAN_ASSERT_EQ(bh.partition_count(), 3u);

    bh.try_acquire("db");
    bh.try_acquire("api");

    TITAN_ASSERT_EQ(bh.current_usage("db"), 1u);
    TITAN_ASSERT_EQ(bh.current_usage("api"), 1u);
    TITAN_ASSERT_EQ(bh.current_usage("file"), 0u);

    bh.release("db");
    bh.release("api");
}

TITAN_TEST(Bulkhead, Stats) {
    Bulkhead bh;
    bh.create_partition("test", 2);

    bh.try_acquire("test");
    bh.try_acquire("test");
    bh.try_acquire("test"); // rejected

    auto s = bh.partition_stats("test");
    TITAN_ASSERT_EQ(s.total_acquired, 2u);
    TITAN_ASSERT_EQ(s.total_rejected, 1u);
    TITAN_ASSERT_EQ(s.current_usage, 2u);

    bh.release("test");
    bh.release("test");
}

TITAN_TEST(Bulkhead, RemovePartition) {
    Bulkhead bh;
    bh.create_partition("temp", 5);
    bh.remove_partition("temp");
    TITAN_ASSERT_FALSE(bh.has_partition("temp"));
}

TITAN_TEST(Bulkhead, DuplicateThrows) {
    Bulkhead bh;
    bh.create_partition("x", 1);
    TITAN_ASSERT_THROWS(bh.create_partition("x", 2), TitanError);
}

TITAN_TEST(Bulkhead, NotFoundThrows) {
    Bulkhead bh;
    TITAN_ASSERT_THROWS(bh.try_acquire("missing"), TitanError);
}

TITAN_TEST(Bulkhead, Guard) {
    Bulkhead bh;
    bh.create_partition("guarded", 2);

    {
        BulkheadGuard g(bh, "guarded");
        TITAN_ASSERT_EQ(bh.current_usage("guarded"), 1u);
    }
    TITAN_ASSERT_EQ(bh.current_usage("guarded"), 0u);
}

TITAN_TEST(Bulkhead, AllStats) {
    Bulkhead bh;
    bh.create_partition("a", 1);
    bh.create_partition("b", 2);
    auto stats = bh.all_stats();
    TITAN_ASSERT_EQ(stats.size(), 2u);
}
