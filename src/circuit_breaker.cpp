#include <titanqueue/circuit_breaker.hpp>

namespace titanqueue {

CircuitBreaker::CircuitBreaker(const std::string& name,
                               const CircuitBreakerConfig& config)
    : name_(name), config_(config) {}

CircuitState CircuitBreaker::state() const {
    std::lock_guard<std::mutex> lock(mtx_);
    // Check if open circuit should transition to half-open
    if (state_ == CircuitState::Open) {
        if (Clock::now() - opened_at_ >= config_.reset_timeout) {
            return CircuitState::HalfOpen;
        }
    }
    return state_;
}

const std::string& CircuitBreaker::name() const { return name_; }

void CircuitBreaker::force_state(CircuitState s) {
    std::lock_guard<std::mutex> lock(mtx_);
    transition_to(s);
}

void CircuitBreaker::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    state_ = CircuitState::Closed;
    consecutive_failures_ = 0;
    consecutive_successes_ = 0;
    stats_ = {};
}

CircuitBreaker::BreakerStats CircuitBreaker::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto s = stats_;
    s.consecutive_failures = consecutive_failures_;
    s.consecutive_successes = consecutive_successes_;
    return s;
}

bool CircuitBreaker::should_allow_request() {
    std::lock_guard<std::mutex> lock(mtx_);

    switch (state_) {
        case CircuitState::Closed:
            return true;

        case CircuitState::Open:
            if (Clock::now() - opened_at_ >= config_.reset_timeout) {
                transition_to(CircuitState::HalfOpen);
                return true; // allow test request
            }
            return false;

        case CircuitState::HalfOpen:
            return true; // allow limited requests for testing
    }
    return false;
}

void CircuitBreaker::on_success() {
    std::lock_guard<std::mutex> lock(mtx_);
    consecutive_failures_ = 0;
    stats_.total_successes++;

    if (state_ == CircuitState::HalfOpen) {
        consecutive_successes_++;
        if (consecutive_successes_ >= config_.success_threshold) {
            transition_to(CircuitState::Closed);
        }
    } else {
        consecutive_successes_++;
    }
}

void CircuitBreaker::on_failure() {
    std::lock_guard<std::mutex> lock(mtx_);
    consecutive_successes_ = 0;
    consecutive_failures_++;
    stats_.total_failures++;

    if (state_ == CircuitState::HalfOpen) {
        transition_to(CircuitState::Open);
    } else if (state_ == CircuitState::Closed &&
               consecutive_failures_ >= config_.failure_threshold) {
        transition_to(CircuitState::Open);
    }
}

void CircuitBreaker::transition_to(CircuitState new_state) {
    if (state_ == new_state) return;
    state_ = new_state;
    stats_.total_state_changes++;

    if (new_state == CircuitState::Open) {
        opened_at_ = Clock::now();
    }
    if (new_state == CircuitState::Closed) {
        consecutive_failures_ = 0;
        consecutive_successes_ = 0;
    }
    if (new_state == CircuitState::HalfOpen) {
        consecutive_successes_ = 0;
    }
}

} // namespace titanqueue
