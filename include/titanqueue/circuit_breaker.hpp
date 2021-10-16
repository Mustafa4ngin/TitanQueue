#pragma once
#include "common.hpp"
#include <mutex>
#include <atomic>
#include <functional>
#include <chrono>
#include <string>

namespace titanqueue {

enum class CircuitState : uint8_t {
    Closed,     // Normal operation — requests flow through
    Open,       // Tripped — requests are rejected immediately
    HalfOpen    // Testing — limited requests allowed to test recovery
};

inline const char* circuit_state_str(CircuitState s) {
    switch (s) {
        case CircuitState::Closed:   return "Closed";
        case CircuitState::Open:     return "Open";
        case CircuitState::HalfOpen: return "HalfOpen";
    }
    return "Unknown";
}

struct CircuitBreakerConfig {
    /// Number of consecutive failures before opening the circuit.
    int failure_threshold = 5;

    /// Duration to keep the circuit open before transitioning to half-open.
    Duration reset_timeout = std::chrono::seconds(30);

    /// Number of successful requests in half-open to close the circuit.
    int success_threshold = 2;

    /// Optional: only count specific exceptions as failures.
    std::function<bool(const std::exception&)> failure_predicate;
};

/// Circuit breaker pattern implementation. Protects a downstream service
/// or resource by tracking failure rates and short-circuiting requests
/// when the failure threshold is exceeded.
class CircuitBreaker {
public:
    explicit CircuitBreaker(const std::string& name = "",
                            const CircuitBreakerConfig& config = {});

    /// Execute a function through the circuit breaker.
    /// Throws TitanError("Circuit breaker open") if the circuit is open.
    template <typename F>
    auto execute(F&& fn) -> decltype(fn());

    /// Current state of the circuit.
    CircuitState state() const;

    /// Name of this circuit breaker instance.
    const std::string& name() const;

    /// Force the circuit to a specific state (for testing/admin).
    void force_state(CircuitState state);

    /// Reset to initial closed state.
    void reset();

    struct BreakerStats {
        uint64_t total_requests = 0;
        uint64_t total_successes = 0;
        uint64_t total_failures = 0;
        uint64_t total_rejected = 0;
        uint64_t total_state_changes = 0;
        int consecutive_failures = 0;
        int consecutive_successes = 0;
    };

    BreakerStats stats() const;

private:
    void on_success();
    void on_failure();
    void transition_to(CircuitState new_state);
    bool should_allow_request();

    std::string name_;
    CircuitBreakerConfig config_;

    mutable std::mutex mtx_;
    CircuitState state_ = CircuitState::Closed;
    int consecutive_failures_ = 0;
    int consecutive_successes_ = 0;
    TimePoint opened_at_;

    mutable BreakerStats stats_;
};

template <typename F>
auto CircuitBreaker::execute(F&& fn) -> decltype(fn()) {
    if (!should_allow_request()) {
        std::lock_guard<std::mutex> lock(mtx_);
        stats_.total_requests++;
        stats_.total_rejected++;
        throw TitanError("Circuit breaker '" + name_ + "' is open");
    }

    {
        std::lock_guard<std::mutex> lock(mtx_);
        stats_.total_requests++;
    }

    try {
        auto result = fn();
        on_success();
        return result;
    } catch (const std::exception& e) {
        bool is_failure = true;
        if (config_.failure_predicate) {
            is_failure = config_.failure_predicate(e);
        }
        if (is_failure) {
            on_failure();
        } else {
            on_success();
        }
        throw;
    }
}

} // namespace titanqueue
