#include <titanqueue/rate_limiter.hpp>
#include <algorithm>

namespace titanqueue {

// --- TokenBucketLimiter ---

TokenBucketLimiter::TokenBucketLimiter(double capacity, double refill_rate)
    : capacity_(capacity), refill_rate_(refill_rate),
      tokens_(capacity), last_refill_(Clock::now()) {}

void TokenBucketLimiter::refill() {
    auto now = Clock::now();
    auto elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_refill_).count();
    if (elapsed_ns <= 0) return;
    // Integer-based nanosecond arithmetic avoids float drift across many refills
    double added = static_cast<double>(elapsed_ns) * refill_rate_ / 1e9;
    tokens_ = std::min(capacity_, tokens_ + added);
    last_refill_ = now;
}

bool TokenBucketLimiter::try_acquire() {
    std::lock_guard<std::mutex> lock(mtx_);
    refill();
    if (tokens_ >= 1.0) {
        tokens_ -= 1.0;
        total_acquired_++;
        return true;
    }
    total_rejected_++;
    return false;
}

void TokenBucketLimiter::acquire() {
    auto start = Clock::now();
    std::unique_lock<std::mutex> lock(mtx_);
    total_waits_++;

    while (true) {
        refill();
        if (tokens_ >= 1.0) {
            tokens_ -= 1.0;
            total_acquired_++;
            auto wait_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                Clock::now() - start).count();
            total_wait_ns_ += static_cast<uint64_t>(wait_ns);
            return;
        }

        // Calculate wait time until a token is available
        double deficit = 1.0 - tokens_;
        double wait_secs = deficit / refill_rate_;
        auto wait_dur = std::chrono::duration_cast<Duration>(
            std::chrono::duration<double>(wait_secs));
        if (wait_dur < std::chrono::microseconds(100)) {
            wait_dur = std::chrono::microseconds(100);
        }

        cv_.wait_for(lock, wait_dur);
    }
}

bool TokenBucketLimiter::acquire_for(Duration timeout) {
    auto start = Clock::now();
    auto deadline = start + timeout;
    std::unique_lock<std::mutex> lock(mtx_);
    total_waits_++;

    while (Clock::now() < deadline) {
        refill();
        if (tokens_ >= 1.0) {
            tokens_ -= 1.0;
            total_acquired_++;
            auto wait_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                Clock::now() - start).count();
            total_wait_ns_ += static_cast<uint64_t>(wait_ns);
            return true;
        }

        double deficit = 1.0 - tokens_;
        double wait_secs = deficit / refill_rate_;
        auto wait_dur = std::chrono::duration_cast<Duration>(
            std::chrono::duration<double>(wait_secs));
        auto remaining = deadline - Clock::now();
        if (wait_dur > remaining) wait_dur = remaining;
        if (wait_dur <= Duration::zero()) break;

        cv_.wait_for(lock, wait_dur);
    }

    total_rejected_++;
    return false;
}

bool TokenBucketLimiter::try_acquire_n(size_t n) {
    std::lock_guard<std::mutex> lock(mtx_);
    refill();
    double needed = static_cast<double>(n);
    if (tokens_ >= needed) {
        tokens_ -= needed;
        total_acquired_ += n;
        return true;
    }
    total_rejected_++;
    return false;
}

double TokenBucketLimiter::available() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto now = Clock::now();
    double elapsed = std::chrono::duration<double>(now - last_refill_).count();
    return std::min(capacity_, tokens_ + elapsed * refill_rate_);
}

double TokenBucketLimiter::capacity() const { return capacity_; }
double TokenBucketLimiter::refill_rate() const { return refill_rate_; }

void TokenBucketLimiter::set_refill_rate(double rate) {
    std::lock_guard<std::mutex> lock(mtx_);
    refill();
    refill_rate_ = rate;
}

void TokenBucketLimiter::set_capacity(double cap) {
    std::lock_guard<std::mutex> lock(mtx_);
    refill();
    capacity_ = cap;
    if (tokens_ > capacity_) tokens_ = capacity_;
}

TokenBucketLimiter::LimiterStats TokenBucketLimiter::stats() const {
    LimiterStats s;
    s.total_acquired = total_acquired_.load();
    s.total_rejected = total_rejected_.load();
    s.total_waits = total_waits_.load();
    auto waits = total_waits_.load();
    if (waits > 0) {
        s.avg_wait_ms = static_cast<double>(total_wait_ns_.load()) / waits / 1e6;
    }
    return s;
}

void TokenBucketLimiter::reset_stats() {
    total_acquired_ = 0;
    total_rejected_ = 0;
    total_waits_ = 0;
    total_wait_ns_ = 0;
}

// --- SlidingWindowLimiter ---

SlidingWindowLimiter::SlidingWindowLimiter(size_t max_ops, Duration window)
    : max_ops_(max_ops), window_(window) {}

void SlidingWindowLimiter::cleanup() {
    auto cutoff = Clock::now() - window_;
    while (!timestamps_.empty() && timestamps_.front() < cutoff) {
        timestamps_.pop_front();
    }
}

bool SlidingWindowLimiter::try_acquire() {
    std::lock_guard<std::mutex> lock(mtx_);
    cleanup();
    if (timestamps_.size() < max_ops_) {
        timestamps_.push_back(Clock::now());
        return true;
    }
    return false;
}

void SlidingWindowLimiter::acquire() {
    std::unique_lock<std::mutex> lock(mtx_);
    while (true) {
        cleanup();
        if (timestamps_.size() < max_ops_) {
            timestamps_.push_back(Clock::now());
            return;
        }
        // Wait until the oldest entry expires
        auto wait_until = timestamps_.front() + window_;
        cv_.wait_until(lock, wait_until);
    }
}

bool SlidingWindowLimiter::acquire_for(Duration timeout) {
    auto deadline = Clock::now() + timeout;
    std::unique_lock<std::mutex> lock(mtx_);
    while (Clock::now() < deadline) {
        cleanup();
        if (timestamps_.size() < max_ops_) {
            timestamps_.push_back(Clock::now());
            return true;
        }
        auto wait_until = timestamps_.front() + window_;
        if (wait_until > deadline) wait_until = deadline;
        cv_.wait_until(lock, wait_until);
    }
    return false;
}

size_t SlidingWindowLimiter::current_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto cutoff = Clock::now() - window_;
    size_t count = 0;
    for (auto& ts : timestamps_) {
        if (ts >= cutoff) count++;
    }
    return count;
}

size_t SlidingWindowLimiter::max_operations() const { return max_ops_; }
Duration SlidingWindowLimiter::window_duration() const { return window_; }

} // namespace titanqueue
