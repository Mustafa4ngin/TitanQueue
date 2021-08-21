#include <titanqueue/retry.hpp>

namespace titanqueue {

RetryEngine::RetryEngine(const RetryPolicy& policy)
    : policy_(policy), rng_(std::random_device{}()) {}

Duration RetryEngine::compute_delay(int attempt) const {
    using namespace std::chrono;
    auto initial_ms = duration_cast<milliseconds>(policy_.initial_delay).count();
    auto max_ms = duration_cast<milliseconds>(policy_.max_delay).count();

    double delay_ms;
    switch (policy_.strategy) {
        case BackoffStrategy::Fixed:
            delay_ms = static_cast<double>(initial_ms);
            break;

        case BackoffStrategy::Linear:
            delay_ms = initial_ms * (attempt + 1);
            break;

        case BackoffStrategy::Exponential:
            delay_ms = initial_ms * std::pow(policy_.multiplier, attempt);
            break;

        case BackoffStrategy::ExponentialWithJitter: {
            double base = initial_ms * std::pow(policy_.multiplier, attempt);
            std::mt19937 local_rng(std::random_device{}());
            std::uniform_real_distribution<double> dist(0.0, base);
            delay_ms = dist(local_rng);
            break;
        }

        default:
            delay_ms = static_cast<double>(initial_ms);
            break;
    }

    if (delay_ms > max_ms) delay_ms = max_ms;
    return milliseconds(static_cast<int64_t>(delay_ms));
}

} // namespace titanqueue
