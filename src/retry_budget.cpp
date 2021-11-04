#include <titanqueue/retry_budget.hpp>
#include <algorithm>

namespace titanqueue {

RetryBudget::RetryBudget(size_t max_retries_per_window, Duration window,
                         size_t min_retries_per_second)
    : max_retries_(max_retries_per_window), window_(window),
      min_per_second_(min_retries_per_second) {}

void RetryBudget::cleanup() {
    auto cutoff = Clock::now() - window_;
    while (!retry_timestamps_.empty() && retry_timestamps_.front() < cutoff) {
        retry_timestamps_.pop_front();
    }
    while (!success_timestamps_.empty() && success_timestamps_.front() < cutoff) {
        success_timestamps_.pop_front();
    }
}

bool RetryBudget::can_retry() {
    std::lock_guard<std::mutex> lock(mtx_);
    cleanup();

    // Always allow minimum retries per second
    auto one_sec_ago = Clock::now() - std::chrono::seconds(1);
    size_t recent_retries = 0;
    for (auto it = retry_timestamps_.rbegin(); it != retry_timestamps_.rend(); ++it) {
        if (*it >= one_sec_ago) recent_retries++;
        else break;
    }
    if (recent_retries < min_per_second_) {
        retry_timestamps_.push_back(Clock::now());
        stats_.total_allowed++;
        return true;
    }

    // Check window budget
    if (retry_timestamps_.size() < max_retries_) {
        retry_timestamps_.push_back(Clock::now());
        stats_.total_allowed++;
        return true;
    }

    stats_.total_denied++;
    return false;
}

void RetryBudget::record_success() {
    std::lock_guard<std::mutex> lock(mtx_);
    success_timestamps_.push_back(Clock::now());
    stats_.total_successes++;
}

size_t RetryBudget::current_retries() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto cutoff = Clock::now() - window_;
    // Deque is chronologically sorted; binary search for cutoff point
    auto it = std::lower_bound(retry_timestamps_.begin(), retry_timestamps_.end(), cutoff);
    return static_cast<size_t>(retry_timestamps_.end() - it);
}

size_t RetryBudget::max_retries() const { return max_retries_; }

size_t RetryBudget::remaining() const {
    size_t current = current_retries();
    return (current < max_retries_) ? max_retries_ - current : 0;
}

double RetryBudget::retry_ratio() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto cutoff = Clock::now() - window_;
    // Binary search on chronologically-sorted deques
    auto r_it = std::lower_bound(retry_timestamps_.begin(), retry_timestamps_.end(), cutoff);
    auto s_it = std::lower_bound(success_timestamps_.begin(), success_timestamps_.end(), cutoff);
    size_t retries = static_cast<size_t>(retry_timestamps_.end() - r_it);
    size_t successes = static_cast<size_t>(success_timestamps_.end() - s_it);
    size_t total = retries + successes;
    return (total > 0) ? static_cast<double>(retries) / total : 0.0;
}

RetryBudget::BudgetStats RetryBudget::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto s = stats_;
    auto cutoff = Clock::now() - window_;
    auto r_it = std::lower_bound(retry_timestamps_.begin(), retry_timestamps_.end(), cutoff);
    auto s_it = std::lower_bound(success_timestamps_.begin(), success_timestamps_.end(), cutoff);
    size_t retries = static_cast<size_t>(retry_timestamps_.end() - r_it);
    size_t successes = static_cast<size_t>(success_timestamps_.end() - s_it);
    size_t total = retries + successes;
    s.current_ratio = (total > 0) ? static_cast<double>(retries) / total : 0.0;
    return s;
}

void RetryBudget::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    retry_timestamps_.clear();
    success_timestamps_.clear();
    stats_ = {};
}

} // namespace titanqueue
