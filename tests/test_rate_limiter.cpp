#include "test_helpers.hpp"
#include <titanqueue/rate_limiter.hpp>
#include <thread>
#include <atomic>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

// --- TokenBucketLimiter ---

TITAN_TEST(TokenBucket, InitialCapacity) {
    TokenBucketLimiter limiter(10.0, 5.0);
    TITAN_ASSERT_NEAR(limiter.available(), 10.0, 0.5);
    TITAN_ASSERT_NEAR(limiter.capacity(), 10.0, 0.01);
    TITAN_ASSERT_NEAR(limiter.refill_rate(), 5.0, 0.01);
}

TITAN_TEST(TokenBucket, TryAcquire) {
    TokenBucketLimiter limiter(3.0, 0.0); // no refill
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_FALSE(limiter.try_acquire()); // empty
}

TITAN_TEST(TokenBucket, Refill) {
    TokenBucketLimiter limiter(5.0, 100.0); // 100 tokens/sec
    // Drain all tokens
    while (limiter.try_acquire()) {}

    // Wait for refill
    std::this_thread::sleep_for(milliseconds(50));
    TITAN_ASSERT_TRUE(limiter.try_acquire());
}

TITAN_TEST(TokenBucket, AcquireBlocking) {
    TokenBucketLimiter limiter(1.0, 100.0); // 1 capacity, 100/sec refill
    limiter.try_acquire(); // drain

    auto start = high_resolution_clock::now();
    limiter.acquire(); // should block briefly
    auto elapsed = duration_cast<milliseconds>(
        high_resolution_clock::now() - start).count();

    TITAN_ASSERT_LT(elapsed, 100); // shouldn't take too long
}

TITAN_TEST(TokenBucket, AcquireForTimeout) {
    TokenBucketLimiter limiter(1.0, 0.01); // very slow refill
    limiter.try_acquire(); // drain

    bool got = limiter.acquire_for(milliseconds(20));
    TITAN_ASSERT_FALSE(got);
}

TITAN_TEST(TokenBucket, TryAcquireN) {
    TokenBucketLimiter limiter(10.0, 0.0);
    TITAN_ASSERT_TRUE(limiter.try_acquire_n(5));
    TITAN_ASSERT_TRUE(limiter.try_acquire_n(5));
    TITAN_ASSERT_FALSE(limiter.try_acquire_n(1));
}

TITAN_TEST(TokenBucket, DynamicRate) {
    TokenBucketLimiter limiter(10.0, 1.0);
    limiter.set_refill_rate(1000.0);
    TITAN_ASSERT_NEAR(limiter.refill_rate(), 1000.0, 0.01);
}

TITAN_TEST(TokenBucket, DynamicCapacity) {
    TokenBucketLimiter limiter(10.0, 1.0);
    limiter.set_capacity(5.0);
    TITAN_ASSERT_NEAR(limiter.capacity(), 5.0, 0.01);
    TITAN_ASSERT_LE(limiter.available(), 5.5);
}

TITAN_TEST(TokenBucket, Stats) {
    TokenBucketLimiter limiter(5.0, 0.0);
    limiter.try_acquire();
    limiter.try_acquire();
    limiter.try_acquire();
    limiter.try_acquire();
    limiter.try_acquire();
    limiter.try_acquire(); // rejected

    auto s = limiter.stats();
    TITAN_ASSERT_EQ(s.total_acquired, 5u);
    TITAN_ASSERT_EQ(s.total_rejected, 1u);
}

TITAN_TEST(TokenBucket, ConcurrentAcquire) {
    TokenBucketLimiter limiter(100.0, 1000.0);
    std::atomic<int> acquired{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&]() {
            for (int j = 0; j < 25; ++j) {
                if (limiter.try_acquire()) acquired++;
            }
        });
    }
    for (auto& t : threads) t.join();

    TITAN_ASSERT_LE(acquired.load(), 100);
    TITAN_ASSERT_GT(acquired.load(), 0);
}

// --- SlidingWindowLimiter ---

TITAN_TEST(SlidingWindow, BasicLimit) {
    SlidingWindowLimiter limiter(3, milliseconds(100));
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_FALSE(limiter.try_acquire()); // at limit
}

TITAN_TEST(SlidingWindow, WindowExpiry) {
    SlidingWindowLimiter limiter(2, milliseconds(50));
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_TRUE(limiter.try_acquire());
    TITAN_ASSERT_FALSE(limiter.try_acquire());

    std::this_thread::sleep_for(milliseconds(60));
    TITAN_ASSERT_TRUE(limiter.try_acquire()); // window expired
}

TITAN_TEST(SlidingWindow, CurrentCount) {
    SlidingWindowLimiter limiter(10, milliseconds(200));
    limiter.try_acquire();
    limiter.try_acquire();
    limiter.try_acquire();
    TITAN_ASSERT_EQ(limiter.current_count(), 3u);
}

TITAN_TEST(SlidingWindow, AcquireBlocking) {
    SlidingWindowLimiter limiter(1, milliseconds(50));
    limiter.try_acquire(); // fill

    auto start = high_resolution_clock::now();
    limiter.acquire(); // should block until window expires
    auto elapsed = duration_cast<milliseconds>(
        high_resolution_clock::now() - start).count();

    TITAN_ASSERT_GE(elapsed, 30); // waited for window
}

TITAN_TEST(SlidingWindow, MaxOps) {
    SlidingWindowLimiter limiter(5, seconds(1));
    TITAN_ASSERT_EQ(limiter.max_operations(), 5u);
}
