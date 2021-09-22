#include "test_helpers.hpp"
#include <titanqueue/barrier.hpp>
#include <thread>
#include <atomic>
#include <vector>

using namespace titanqueue;

// --- CountdownLatch ---
TITAN_TEST(CountdownLatch, BasicCountdown) {
    CountdownLatch latch(3);
    TITAN_ASSERT_EQ(latch.current_count(), 3);
    TITAN_ASSERT_FALSE(latch.is_released());
    latch.count_down();
    latch.count_down();
    latch.count_down();
    TITAN_ASSERT_TRUE(latch.is_released());
    TITAN_ASSERT_EQ(latch.current_count(), 0);
}

TITAN_TEST(CountdownLatch, WaitBlocks) {
    CountdownLatch latch(1);
    std::atomic<bool> released{false};
    std::thread t([&]() {
        latch.wait();
        released = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    TITAN_ASSERT_FALSE(released.load());
    latch.count_down();
    t.join();
    TITAN_ASSERT_TRUE(released.load());
}

TITAN_TEST(CountdownLatch, WaitForTimeout) {
    CountdownLatch latch(1);
    bool result = latch.wait_for(std::chrono::milliseconds(10));
    TITAN_ASSERT_FALSE(result);
}

TITAN_TEST(CountdownLatch, ZeroImmediate) {
    CountdownLatch latch(0);
    TITAN_ASSERT_TRUE(latch.is_released());
    latch.wait(); // should not block
}

TITAN_TEST(CountdownLatch, MultipleThreads) {
    CountdownLatch latch(4);
    std::atomic<int> count{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&]() {
            count.fetch_add(1);
            latch.count_down();
        });
    }

    latch.wait();
    TITAN_ASSERT_EQ(count.load(), 4);
    for (auto& t : threads) t.join();
}

TITAN_TEST(CountdownLatch, NegativeThrows) {
    TITAN_ASSERT_THROWS(CountdownLatch(-1), TitanError);
}

// --- Barrier ---
TITAN_TEST(Barrier, TwoThreads) {
    Barrier barrier(2);
    std::atomic<int> phase{0};

    std::thread t1([&]() {
        phase.fetch_add(1);
        barrier.arrive_and_wait();
        TITAN_ASSERT_EQ(phase.load(), 2);
    });
    std::thread t2([&]() {
        phase.fetch_add(1);
        barrier.arrive_and_wait();
        TITAN_ASSERT_EQ(phase.load(), 2);
    });

    t1.join();
    t2.join();
}

TITAN_TEST(Barrier, Generation) {
    Barrier barrier(2);
    auto gen0 = barrier.generation();

    std::thread t1([&]() { barrier.arrive_and_wait(); });
    std::thread t2([&]() { barrier.arrive_and_wait(); });
    t1.join();
    t2.join();

    TITAN_ASSERT_EQ(barrier.generation(), gen0 + 1);
}

TITAN_TEST(Barrier, Reusable) {
    Barrier barrier(2);

    for (int round = 0; round < 3; ++round) {
        std::thread t1([&]() { barrier.arrive_and_wait(); });
        std::thread t2([&]() { barrier.arrive_and_wait(); });
        t1.join();
        t2.join();
    }
    TITAN_ASSERT_EQ(barrier.generation(), 3u);
}

TITAN_TEST(Barrier, WaitForTimeout) {
    Barrier barrier(2);
    bool result = barrier.arrive_and_wait_for(std::chrono::milliseconds(10));
    TITAN_ASSERT_FALSE(result);
}

TITAN_TEST(Barrier, InvalidCountThrows) {
    TITAN_ASSERT_THROWS(Barrier(0), TitanError);
    TITAN_ASSERT_THROWS(Barrier(-1), TitanError);
}

// --- OnceFlag ---
TITAN_TEST(OnceFlag, CallsOnce) {
    OnceFlag flag;
    int counter = 0;
    flag.call_once([&]() { ++counter; });
    flag.call_once([&]() { ++counter; });
    flag.call_once([&]() { ++counter; });
    TITAN_ASSERT_EQ(counter, 1);
    TITAN_ASSERT_TRUE(flag.has_run());
}

TITAN_TEST(OnceFlag, ConcurrentCallOnce) {
    OnceFlag flag;
    std::atomic<int> counter{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 10; ++i) {
        threads.emplace_back([&]() {
            flag.call_once([&]() { counter.fetch_add(1); });
        });
    }
    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(counter.load(), 1);
}

TITAN_TEST(OnceFlag, InitialState) {
    OnceFlag flag;
    TITAN_ASSERT_FALSE(flag.has_run());
}

// --- SpinLock ---
TITAN_TEST(SpinLock, BasicLockUnlock) {
    SpinLock sl;
    sl.lock();
    sl.unlock();
}

TITAN_TEST(SpinLock, TryLock) {
    SpinLock sl;
    TITAN_ASSERT_TRUE(sl.try_lock());
    TITAN_ASSERT_FALSE(sl.try_lock());
    sl.unlock();
    TITAN_ASSERT_TRUE(sl.try_lock());
    sl.unlock();
}

TITAN_TEST(SpinLock, ConcurrentAccess) {
    SpinLock sl;
    int counter = 0;

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&]() {
            for (int j = 0; j < 100; ++j) {
                sl.lock();
                ++counter;
                sl.unlock();
            }
        });
    }
    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(counter, 400);
}

TITAN_TEST(SpinLock, IsLockedNonDestructive) {
    SpinLock sl;
    TITAN_ASSERT_FALSE(sl.is_locked());

    sl.lock();
    TITAN_ASSERT_TRUE(sl.is_locked());
    // Multiple is_locked calls should not affect state
    TITAN_ASSERT_TRUE(sl.is_locked());
    TITAN_ASSERT_TRUE(sl.is_locked());

    sl.unlock();
    TITAN_ASSERT_FALSE(sl.is_locked());
}

TITAN_TEST(SpinLock, TryLockSetsIsLocked) {
    SpinLock sl;
    TITAN_ASSERT_FALSE(sl.is_locked());
    bool got = sl.try_lock();
    TITAN_ASSERT_TRUE(got);
    TITAN_ASSERT_TRUE(sl.is_locked());
    sl.unlock();
    TITAN_ASSERT_FALSE(sl.is_locked());
}
