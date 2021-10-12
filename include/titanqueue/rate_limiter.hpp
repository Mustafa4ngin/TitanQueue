#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <deque>

namespace titanqueue {

/// Token bucket rate limiter. Controls the rate at which tasks can be
/// dispatched. Tokens are added at a fixed rate and consumed by each task.
class TokenBucketLimiter {
public:
    /// Create a rate limiter with the given capacity and refill rate.
    /// @param capacity Maximum number of tokens in the bucket.
    /// @param refill_rate Number of tokens added per second.
    TokenBucketLimiter(double capacity, double refill_rate);

    /// Try to acquire a token without blocking.
    /// @return true if a token was acquired, false if bucket is empty.
    bool try_acquire();

    /// Acquire a token, blocking until one is available.
    void acquire();

    /// Acquire a token with a timeout.
    /// @return true if acquired, false if timed out.
    bool acquire_for(Duration timeout);

    /// Acquire N tokens at once (for batch operations).
    bool try_acquire_n(size_t n);

    /// Current number of available tokens (approximate).
    double available() const;

    /// Maximum capacity of the bucket.
    double capacity() const;

    /// Current refill rate (tokens per second).
    double refill_rate() const;

    /// Change the refill rate dynamically.
    void set_refill_rate(double rate);

    /// Change the capacity dynamically.
    void set_capacity(double cap);

    struct LimiterStats {
        uint64_t total_acquired = 0;
        uint64_t total_rejected = 0;
        uint64_t total_waits = 0;
        double avg_wait_ms = 0;
    };

    LimiterStats stats() const;
    void reset_stats();

private:
    void refill();

    double capacity_;
    double refill_rate_;
    double tokens_;
    TimePoint last_refill_;

    mutable std::mutex mtx_;
    std::condition_variable cv_;

    // Stats
    mutable std::atomic<uint64_t> total_acquired_{0};
    mutable std::atomic<uint64_t> total_rejected_{0};
    mutable std::atomic<uint64_t> total_waits_{0};
    mutable std::atomic<uint64_t> total_wait_ns_{0};
};

/// Sliding window rate limiter. Limits the number of operations within
/// a fixed time window.
class SlidingWindowLimiter {
public:
    /// @param max_ops Maximum operations allowed in the window.
    /// @param window Duration of the sliding window.
    SlidingWindowLimiter(size_t max_ops, Duration window);

    bool try_acquire();
    void acquire();
    bool acquire_for(Duration timeout);

    size_t current_count() const;
    size_t max_operations() const;
    Duration window_duration() const;

private:
    void cleanup();

    size_t max_ops_;
    Duration window_;
    std::deque<TimePoint> timestamps_;
    mutable std::mutex mtx_;
    std::condition_variable cv_;
};

} // namespace titanqueue
