#pragma once
#include "common.hpp"
#include <functional>
#include <random>
#include <thread>
#include <chrono>
#include <cmath>

namespace titanqueue {

enum class BackoffStrategy {
    Fixed,
    Linear,
    Exponential,
    ExponentialWithJitter
};

struct RetryPolicy {
    int max_attempts = 3;
    Duration initial_delay = std::chrono::milliseconds(100);
    Duration max_delay = std::chrono::seconds(30);
    double multiplier = 2.0;
    BackoffStrategy strategy = BackoffStrategy::Exponential;
    std::function<bool(const std::exception&)> should_retry;

    static RetryPolicy none() {
        RetryPolicy p;
        p.max_attempts = 1;
        return p;
    }

    static RetryPolicy fixed(int attempts, Duration delay) {
        RetryPolicy p;
        p.max_attempts = attempts;
        p.initial_delay = delay;
        p.strategy = BackoffStrategy::Fixed;
        return p;
    }

    static RetryPolicy exponential(int attempts, Duration initial,
                                    double mult = 2.0) {
        RetryPolicy p;
        p.max_attempts = attempts;
        p.initial_delay = initial;
        p.multiplier = mult;
        p.strategy = BackoffStrategy::Exponential;
        return p;
    }

    static RetryPolicy exponential_with_jitter(int attempts, Duration initial,
                                                double mult = 2.0) {
        RetryPolicy p;
        p.max_attempts = attempts;
        p.initial_delay = initial;
        p.multiplier = mult;
        p.strategy = BackoffStrategy::ExponentialWithJitter;
        return p;
    }
};

class RetryEngine {
public:
    explicit RetryEngine(const RetryPolicy& policy = {});

    template <typename F>
    auto execute(F&& fn) -> decltype(fn());

    Duration compute_delay(int attempt) const;

    struct RetryStats {
        int total_attempts = 0;
        int successful_attempt = -1;
        Duration total_delay = Duration::zero();
        std::vector<std::string> errors;
    };

    const RetryStats& last_stats() const { return stats_; }
    void set_policy(const RetryPolicy& policy) { policy_ = policy; }

private:
    RetryPolicy policy_;
    RetryStats stats_;
    std::mt19937 rng_;
};

template <typename F>
auto RetryEngine::execute(F&& fn) -> decltype(fn()) {
    stats_ = {};
    std::exception_ptr last_ex;

    for (int attempt = 0; attempt < policy_.max_attempts; ++attempt) {
        stats_.total_attempts = attempt + 1;
        try {
            auto result = fn();
            stats_.successful_attempt = attempt;
            return result;
        } catch (const std::exception& e) {
            stats_.errors.push_back(e.what());
            last_ex = std::current_exception();

            if (policy_.should_retry && !policy_.should_retry(e)) {
                break;
            }

            if (attempt + 1 < policy_.max_attempts) {
                auto delay = compute_delay(attempt);
                stats_.total_delay += delay;
                std::this_thread::sleep_for(delay);
            }
        }
    }

    std::rethrow_exception(last_ex);
}

} // namespace titanqueue
