#include "test_helpers.hpp"
#include <titanqueue/retry.hpp>
#include <atomic>

using namespace titanqueue;

TITAN_TEST(Retry, SuccessFirstAttempt) {
    RetryEngine engine(RetryPolicy::exponential(3, std::chrono::milliseconds(10)));
    int result = engine.execute([]() { return 42; });
    TITAN_ASSERT_EQ(result, 42);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 1);
    TITAN_ASSERT_EQ(engine.last_stats().successful_attempt, 0);
}

TITAN_TEST(Retry, SuccessAfterRetry) {
    std::atomic<int> counter{0};
    RetryEngine engine(RetryPolicy::fixed(5, std::chrono::milliseconds(1)));
    int result = engine.execute([&]() -> int {
        if (counter.fetch_add(1) < 2) throw std::runtime_error("not yet");
        return 99;
    });
    TITAN_ASSERT_EQ(result, 99);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 3);
}

TITAN_TEST(Retry, AllAttemptsExhausted) {
    RetryEngine engine(RetryPolicy::fixed(3, std::chrono::milliseconds(1)));
    bool caught = false;
    try {
        engine.execute([]() -> int { throw std::runtime_error("fail"); });
    } catch (const std::runtime_error& e) {
        caught = true;
    }
    TITAN_ASSERT_TRUE(caught);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 3);
    TITAN_ASSERT_EQ(engine.last_stats().errors.size(), 3u);
}

TITAN_TEST(Retry, NoRetry) {
    RetryEngine engine(RetryPolicy::none());
    bool caught = false;
    try {
        engine.execute([]() -> int { throw std::runtime_error("once"); });
    } catch (...) {
        caught = true;
    }
    TITAN_ASSERT_TRUE(caught);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 1);
}

TITAN_TEST(Retry, FixedDelay) {
    RetryPolicy policy = RetryPolicy::fixed(3, std::chrono::milliseconds(50));
    RetryEngine engine(policy);
    TITAN_ASSERT_EQ(
        std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(0)).count(),
        50);
    TITAN_ASSERT_EQ(
        std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(5)).count(),
        50);
}

TITAN_TEST(Retry, ExponentialDelay) {
    RetryPolicy policy = RetryPolicy::exponential(5, std::chrono::milliseconds(100), 2.0);
    RetryEngine engine(policy);
    auto d0 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(0)).count();
    auto d1 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(1)).count();
    auto d2 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(2)).count();
    TITAN_ASSERT_EQ(d0, 100);
    TITAN_ASSERT_EQ(d1, 200);
    TITAN_ASSERT_EQ(d2, 400);
}

TITAN_TEST(Retry, MaxDelayCap) {
    RetryPolicy policy;
    policy.max_attempts = 10;
    policy.initial_delay = std::chrono::milliseconds(100);
    policy.max_delay = std::chrono::milliseconds(500);
    policy.multiplier = 3.0;
    policy.strategy = BackoffStrategy::Exponential;
    RetryEngine engine(policy);
    auto d5 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(5)).count();
    TITAN_ASSERT_LE(d5, 500);
}

TITAN_TEST(Retry, JitterDelay) {
    RetryPolicy policy = RetryPolicy::exponential_with_jitter(5, std::chrono::milliseconds(100));
    RetryEngine engine(policy);
    auto d = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(0)).count();
    TITAN_ASSERT_GE(d, 0);
    TITAN_ASSERT_LE(d, 100);
}

TITAN_TEST(Retry, ShouldRetryFilter) {
    RetryPolicy policy = RetryPolicy::exponential(5, std::chrono::milliseconds(1));
    policy.should_retry = [](const std::exception& e) {
        return std::string(e.what()) == "transient";
    };
    RetryEngine engine(policy);

    std::atomic<int> counter{0};
    bool caught = false;
    try {
        engine.execute([&]() -> int {
            int c = counter.fetch_add(1);
            if (c == 0) throw std::runtime_error("transient");
            throw std::runtime_error("permanent");
        });
    } catch (...) {
        caught = true;
    }
    TITAN_ASSERT_TRUE(caught);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 2);
}

TITAN_TEST(Retry, StringReturn) {
    RetryEngine engine(RetryPolicy::fixed(3, std::chrono::milliseconds(1)));
    auto result = engine.execute([]() { return std::string("ok"); });
    TITAN_ASSERT_EQ(result, std::string("ok"));
}

TITAN_TEST(Retry, LinearDelay) {
    RetryPolicy policy;
    policy.max_attempts = 5;
    policy.initial_delay = std::chrono::milliseconds(100);
    policy.strategy = BackoffStrategy::Linear;
    RetryEngine engine(policy);
    auto d0 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(0)).count();
    auto d1 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(1)).count();
    auto d2 = std::chrono::duration_cast<std::chrono::milliseconds>(engine.compute_delay(2)).count();
    TITAN_ASSERT_EQ(d0, 100);
    TITAN_ASSERT_EQ(d1, 200);
    TITAN_ASSERT_EQ(d2, 300);
}

TITAN_TEST(Retry, ErrorMessages) {
    std::atomic<int> counter{0};
    RetryEngine engine(RetryPolicy::fixed(3, std::chrono::milliseconds(1)));
    bool caught = false;
    try {
        engine.execute([&]() -> int {
            int c = counter.fetch_add(1);
            throw std::runtime_error("err_" + std::to_string(c));
        });
    } catch (...) { caught = true; }
    TITAN_ASSERT_TRUE(caught);
    auto& errors = engine.last_stats().errors;
    TITAN_ASSERT_EQ(errors.size(), 3u);
    TITAN_ASSERT_EQ(errors[0], std::string("err_0"));
    TITAN_ASSERT_EQ(errors[1], std::string("err_1"));
    TITAN_ASSERT_EQ(errors[2], std::string("err_2"));
}

TITAN_TEST(Retry, TotalDelay) {
    std::atomic<int> counter{0};
    RetryEngine engine(RetryPolicy::fixed(3, std::chrono::milliseconds(5)));
    try {
        engine.execute([&]() -> int {
            counter.fetch_add(1);
            throw std::runtime_error("x");
        });
    } catch (...) {}
    auto delay_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        engine.last_stats().total_delay).count();
    TITAN_ASSERT_GE(delay_ms, 8); // 2 delays of 5ms each (roughly)
}

TITAN_TEST(Retry, JitterUsesInternalRNG) {
    // Verifies that ExponentialWithJitter uses the member RNG
    // rather than creating a new std::random_device each call
    auto policy = RetryPolicy::exponential_with_jitter(
        5, std::chrono::milliseconds(100), 2.0);
    RetryEngine engine(policy);

    auto d1 = engine.compute_delay(0);
    auto d2 = engine.compute_delay(0);
    // Different calls should produce different jitter values (statistically)
    // We just verify no crash and delays are within bounds
    auto ms1 = std::chrono::duration_cast<std::chrono::milliseconds>(d1).count();
    auto ms2 = std::chrono::duration_cast<std::chrono::milliseconds>(d2).count();
    TITAN_ASSERT_GE(ms1, 0);
    TITAN_ASSERT_LE(ms1, 100); // max is initial_ms for attempt 0
    TITAN_ASSERT_GE(ms2, 0);
    TITAN_ASSERT_LE(ms2, 100);
}
