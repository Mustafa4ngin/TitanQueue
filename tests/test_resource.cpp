#include "test_helpers.hpp"
#include <titanqueue/resource.hpp>
#include <thread>
#include <atomic>

using namespace titanqueue;

// --- Semaphore ---
TITAN_TEST(Semaphore, BasicAcquireRelease) {
    Semaphore sem(2);
    TITAN_ASSERT_EQ(sem.available(), 2);
    sem.acquire();
    TITAN_ASSERT_EQ(sem.available(), 1);
    sem.release();
    TITAN_ASSERT_EQ(sem.available(), 2);
}

TITAN_TEST(Semaphore, TryAcquire) {
    Semaphore sem(1);
    TITAN_ASSERT_TRUE(sem.try_acquire());
    TITAN_ASSERT_FALSE(sem.try_acquire());
    sem.release();
    TITAN_ASSERT_TRUE(sem.try_acquire());
}

TITAN_TEST(Semaphore, TryAcquireFor) {
    Semaphore sem(0);
    bool result = sem.try_acquire_for(std::chrono::milliseconds(10));
    TITAN_ASSERT_FALSE(result);
}

TITAN_TEST(Semaphore, ConcurrentAccess) {
    Semaphore sem(3);
    std::atomic<int> max_concurrent{0};
    std::atomic<int> current{0};

    auto worker = [&]() {
        for (int i = 0; i < 5; ++i) {
            sem.acquire();
            int c = current.fetch_add(1) + 1;
            int prev = max_concurrent.load();
            while (c > prev && !max_concurrent.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            current.fetch_sub(1);
            sem.release();
        }
    };

    std::vector<std::thread> threads;
    for (int i = 0; i < 6; ++i) threads.emplace_back(worker);
    for (auto& t : threads) t.join();

    TITAN_ASSERT_LE(max_concurrent.load(), 3);
}

TITAN_TEST(Semaphore, InitialCount) {
    Semaphore sem(5);
    TITAN_ASSERT_EQ(sem.initial_count(), 5);
}

TITAN_TEST(Semaphore, BlockAndRelease) {
    Semaphore sem(0);
    bool acquired = false;
    std::thread t([&]() {
        sem.acquire();
        acquired = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    TITAN_ASSERT_FALSE(acquired);
    sem.release();
    t.join();
    TITAN_ASSERT_TRUE(acquired);
}

// --- ResourceLimiter ---
TITAN_TEST(ResourceLimiter, RegisterAndCheck) {
    ResourceLimiter rl;
    rl.register_resource("db", 5);
    TITAN_ASSERT_TRUE(rl.has_resource("db"));
    TITAN_ASSERT_FALSE(rl.has_resource("api"));
}

TITAN_TEST(ResourceLimiter, AcquireRelease) {
    ResourceLimiter rl;
    rl.register_resource("db", 2);
    rl.acquire("db");
    TITAN_ASSERT_EQ(rl.available("db"), 1);
    rl.release("db");
    TITAN_ASSERT_EQ(rl.available("db"), 2);
}

TITAN_TEST(ResourceLimiter, TryAcquire) {
    ResourceLimiter rl;
    rl.register_resource("api", 1);
    TITAN_ASSERT_TRUE(rl.try_acquire("api"));
    TITAN_ASSERT_FALSE(rl.try_acquire("api"));
    rl.release("api");
}

TITAN_TEST(ResourceLimiter, Limit) {
    ResourceLimiter rl;
    rl.register_resource("gpu", 4);
    TITAN_ASSERT_EQ(rl.limit("gpu"), 4);
}

TITAN_TEST(ResourceLimiter, DuplicateRegistrationThrows) {
    ResourceLimiter rl;
    rl.register_resource("x", 1);
    TITAN_ASSERT_THROWS(rl.register_resource("x", 2), TitanError);
}

TITAN_TEST(ResourceLimiter, UnregisteredThrows) {
    ResourceLimiter rl;
    TITAN_ASSERT_THROWS(rl.acquire("nonexistent"), TitanError);
}

TITAN_TEST(ResourceLimiter, Stats) {
    ResourceLimiter rl;
    rl.register_resource("db", 2);
    rl.acquire("db");
    rl.release("db");
    auto stats = rl.resource_stats("db");
    TITAN_ASSERT_EQ(stats.name, std::string("db"));
    TITAN_ASSERT_EQ(stats.limit, 2);
    TITAN_ASSERT_EQ(stats.total_acquisitions, 1u);
}

TITAN_TEST(ResourceLimiter, AllStats) {
    ResourceLimiter rl;
    rl.register_resource("a", 1);
    rl.register_resource("b", 2);
    auto all = rl.all_stats();
    TITAN_ASSERT_EQ(all.size(), 2u);
}

TITAN_TEST(ResourceLimiter, ResourceCount) {
    ResourceLimiter rl;
    TITAN_ASSERT_EQ(rl.resource_count(), 0u);
    rl.register_resource("x", 1);
    TITAN_ASSERT_EQ(rl.resource_count(), 1u);
}

TITAN_TEST(ResourceLimiter, TryAcquireForTimeout) {
    ResourceLimiter rl;
    rl.register_resource("slow", 0);
    bool got = rl.try_acquire_for("slow", std::chrono::milliseconds(10));
    TITAN_ASSERT_FALSE(got);
    auto stats = rl.resource_stats("slow");
    TITAN_ASSERT_EQ(stats.total_timeouts, 1u);
}

// --- ResourceGuard ---
TITAN_TEST(ResourceGuard, RAII) {
    ResourceLimiter rl;
    rl.register_resource("r", 1);
    {
        ResourceGuard guard(rl, "r");
        TITAN_ASSERT_EQ(rl.available("r"), 0);
    }
    TITAN_ASSERT_EQ(rl.available("r"), 1);
}

TITAN_TEST(ResourceGuard, ConcurrentGuards) {
    ResourceLimiter rl;
    rl.register_resource("lock", 2);
    std::atomic<int> max_held{0};
    std::atomic<int> current{0};

    auto worker = [&]() {
        for (int i = 0; i < 3; ++i) {
            ResourceGuard guard(rl, "lock");
            int c = current.fetch_add(1) + 1;
            int prev = max_held.load();
            while (c > prev && !max_held.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            current.fetch_sub(1);
        }
    };

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) threads.emplace_back(worker);
    for (auto& t : threads) t.join();

    TITAN_ASSERT_LE(max_held.load(), 2);
}
