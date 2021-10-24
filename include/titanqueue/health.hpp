#pragma once
#include "common.hpp"
#include <string>
#include <vector>
#include <mutex>
#include <functional>
#include <sstream>
#include <unordered_map>

namespace titanqueue {

/// Overall health status of the system.
enum class HealthStatus : uint8_t {
    Healthy,
    Degraded,
    Unhealthy
};

inline const char* health_status_str(HealthStatus s) {
    switch (s) {
        case HealthStatus::Healthy:   return "Healthy";
        case HealthStatus::Degraded:  return "Degraded";
        case HealthStatus::Unhealthy: return "Unhealthy";
    }
    return "Unknown";
}

/// Result of a single health check.
struct HealthCheckResult {
    std::string name;
    HealthStatus status;
    std::string message;
    double value = 0.0;       // metric value that was evaluated
    double threshold = 0.0;   // threshold used for evaluation
};

/// Configurable thresholds for health evaluation.
struct HealthThresholds {
    /// Queue depth thresholds.
    size_t queue_depth_warning = 100;
    size_t queue_depth_critical = 500;

    /// Failure rate thresholds (0.0 - 1.0).
    double failure_rate_warning = 0.05;    // 5%
    double failure_rate_critical = 0.20;   // 20%

    /// Latency percentile thresholds (milliseconds).
    double latency_p95_warning = 100.0;
    double latency_p95_critical = 500.0;
    double latency_p99_warning = 200.0;
    double latency_p99_critical = 1000.0;

    /// Thread pool utilization thresholds (0.0 - 1.0).
    double utilization_warning = 0.80;     // 80%
    double utilization_critical = 0.95;    // 95%
};

/// Evaluates system health based on configurable thresholds.
/// Checks queue depth, failure rate, latency percentiles, and thread utilization.
class HealthChecker {
public:
    explicit HealthChecker(HealthThresholds thresholds = {});

    /// Set thresholds.
    void set_thresholds(HealthThresholds thresholds);

    /// Get current thresholds.
    const HealthThresholds& thresholds() const;

    /// Check queue depth health.
    HealthCheckResult check_queue_depth(size_t current_depth) const;

    /// Check failure rate health.
    HealthCheckResult check_failure_rate(uint64_t completed, uint64_t failed) const;

    /// Check latency health (p95 and p99 in ms).
    HealthCheckResult check_latency(double p95_ms, double p99_ms) const;

    /// Check thread pool utilization health.
    HealthCheckResult check_utilization(size_t active_threads,
                                        size_t total_threads) const;

    /// Run all checks with provided metrics and return overall status.
    struct SystemMetrics {
        size_t queue_depth = 0;
        uint64_t tasks_completed = 0;
        uint64_t tasks_failed = 0;
        double latency_p95_ms = 0.0;
        double latency_p99_ms = 0.0;
        size_t active_threads = 0;
        size_t total_threads = 1;
    };

    /// Evaluate all health checks.
    std::vector<HealthCheckResult> evaluate(const SystemMetrics& metrics) const;

    /// Get overall status from a set of results.
    static HealthStatus overall_status(const std::vector<HealthCheckResult>& results);

    /// Generate a human-readable health report.
    std::string report(const SystemMetrics& metrics) const;

    /// Register a custom health check.
    void add_custom_check(const std::string& name,
                          std::function<HealthCheckResult()> check);

    /// Remove a custom check.
    void remove_custom_check(const std::string& name);

    /// Number of custom checks registered.
    size_t custom_check_count() const;

private:
    HealthThresholds thresholds_;
    mutable std::mutex mtx_;
    std::vector<std::pair<std::string, std::function<HealthCheckResult()>>> custom_checks_;
};

} // namespace titanqueue
