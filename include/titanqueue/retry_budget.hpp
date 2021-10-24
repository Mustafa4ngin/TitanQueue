#pragma once
#include "common.hpp"
#include <mutex>
#include <atomic>
#include <chrono>
#include <deque>

namespace titanqueue {

/// Controls the total number of retries allowed across all tasks within
/// a time window. Prevents retry storms from overwhelming downstream services.
class RetryBudget {
public:
    /// @param max_retries_per_window Maximum retries allowed in the window.
    /// @param window Duration of the sliding window.
    /// @param min_retries_per_second Minimum retries always allowed (floor).
    RetryBudget(size_t max_retries_per_window, Duration window,
                size_t min_retries_per_second = 1);

    /// Check if a retry is allowed.
    bool can_retry();

    /// Record a successful request (replenishes budget).
    void record_success();

    /// Current retry count in the window.
    size_t current_retries() const;

    /// Maximum retries allowed.
    size_t max_retries() const;

    /// Remaining budget.
    size_t remaining() const;

    /// Ratio of retries to total requests (lower is healthier).
    double retry_ratio() const;

    struct BudgetStats {
        uint64_t total_allowed = 0;
        uint64_t total_denied = 0;
        uint64_t total_successes = 0;
        double current_ratio = 0;
    };

    BudgetStats stats() const;
    void reset();

private:
    void cleanup();

    size_t max_retries_;
    Duration window_;
    size_t min_per_second_;
    mutable std::mutex mtx_;
    std::deque<TimePoint> retry_timestamps_;
    std::deque<TimePoint> success_timestamps_;
    mutable BudgetStats stats_;
};

} // namespace titanqueue
