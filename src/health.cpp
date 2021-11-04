#include <titanqueue/health.hpp>

namespace titanqueue {

HealthChecker::HealthChecker(HealthThresholds thresholds)
    : thresholds_(thresholds) {}

void HealthChecker::set_thresholds(HealthThresholds thresholds) {
    std::lock_guard<std::mutex> lock(mtx_);
    thresholds_ = thresholds;
}

const HealthThresholds& HealthChecker::thresholds() const {
    return thresholds_;
}

HealthCheckResult HealthChecker::check_queue_depth(size_t current_depth) const {
    HealthCheckResult result;
    result.name = "queue_depth";
    result.value = static_cast<double>(current_depth);

    if (current_depth >= thresholds_.queue_depth_critical) {
        result.status = HealthStatus::Unhealthy;
        result.threshold = static_cast<double>(thresholds_.queue_depth_critical);
        result.message = "Queue depth critical: " + std::to_string(current_depth) +
                         " >= " + std::to_string(thresholds_.queue_depth_critical);
    } else if (current_depth >= thresholds_.queue_depth_warning) {
        result.status = HealthStatus::Degraded;
        result.threshold = static_cast<double>(thresholds_.queue_depth_warning);
        result.message = "Queue depth warning: " + std::to_string(current_depth) +
                         " >= " + std::to_string(thresholds_.queue_depth_warning);
    } else {
        result.status = HealthStatus::Healthy;
        result.threshold = static_cast<double>(thresholds_.queue_depth_warning);
        result.message = "Queue depth OK: " + std::to_string(current_depth);
    }
    return result;
}

HealthCheckResult HealthChecker::check_failure_rate(uint64_t completed,
                                                     uint64_t failed) const {
    HealthCheckResult result;
    result.name = "failure_rate";

    uint64_t total = completed + failed;
    double rate = (total > 0) ? static_cast<double>(failed) / total : 0.0;
    result.value = rate;

    if (rate >= thresholds_.failure_rate_critical) {
        result.status = HealthStatus::Unhealthy;
        result.threshold = thresholds_.failure_rate_critical;
        result.message = "Failure rate critical: " +
                         std::to_string(static_cast<int>(rate * 100)) + "%";
    } else if (rate >= thresholds_.failure_rate_warning) {
        result.status = HealthStatus::Degraded;
        result.threshold = thresholds_.failure_rate_warning;
        result.message = "Failure rate warning: " +
                         std::to_string(static_cast<int>(rate * 100)) + "%";
    } else {
        result.status = HealthStatus::Healthy;
        result.threshold = thresholds_.failure_rate_warning;
        result.message = "Failure rate OK: " +
                         std::to_string(static_cast<int>(rate * 100)) + "%";
    }
    return result;
}

HealthCheckResult HealthChecker::check_latency(double p95_ms,
                                                double p99_ms) const {
    HealthCheckResult result;
    result.name = "latency";
    result.value = p99_ms; // use p99 as primary metric

    if (p99_ms >= thresholds_.latency_p99_critical ||
        p95_ms >= thresholds_.latency_p95_critical) {
        result.status = HealthStatus::Unhealthy;
        result.threshold = thresholds_.latency_p99_critical;
        result.message = "Latency critical: p95=" +
                         std::to_string(static_cast<int>(p95_ms)) + "ms, p99=" +
                         std::to_string(static_cast<int>(p99_ms)) + "ms";
    } else if (p99_ms >= thresholds_.latency_p99_warning ||
               p95_ms >= thresholds_.latency_p95_warning) {
        result.status = HealthStatus::Degraded;
        result.threshold = thresholds_.latency_p99_warning;
        result.message = "Latency warning: p95=" +
                         std::to_string(static_cast<int>(p95_ms)) + "ms, p99=" +
                         std::to_string(static_cast<int>(p99_ms)) + "ms";
    } else {
        result.status = HealthStatus::Healthy;
        result.threshold = thresholds_.latency_p95_warning;
        result.message = "Latency OK: p95=" +
                         std::to_string(static_cast<int>(p95_ms)) + "ms, p99=" +
                         std::to_string(static_cast<int>(p99_ms)) + "ms";
    }
    return result;
}

HealthCheckResult HealthChecker::check_utilization(size_t active_threads,
                                                    size_t total_threads) const {
    HealthCheckResult result;
    result.name = "thread_utilization";

    double util = (total_threads > 0) ?
                  static_cast<double>(active_threads) / total_threads : 0.0;
    result.value = util;

    if (util >= thresholds_.utilization_critical) {
        result.status = HealthStatus::Unhealthy;
        result.threshold = thresholds_.utilization_critical;
        result.message = "Utilization critical: " +
                         std::to_string(static_cast<int>(util * 100)) + "%";
    } else if (util >= thresholds_.utilization_warning) {
        result.status = HealthStatus::Degraded;
        result.threshold = thresholds_.utilization_warning;
        result.message = "Utilization warning: " +
                         std::to_string(static_cast<int>(util * 100)) + "%";
    } else {
        result.status = HealthStatus::Healthy;
        result.threshold = thresholds_.utilization_warning;
        result.message = "Utilization OK: " +
                         std::to_string(static_cast<int>(util * 100)) + "%";
    }
    return result;
}

std::vector<HealthCheckResult> HealthChecker::evaluate(
    const SystemMetrics& metrics) const {
    std::vector<HealthCheckResult> results;
    results.reserve(4 + custom_checks_.size());
    results.push_back(check_queue_depth(metrics.queue_depth));
    results.push_back(check_failure_rate(metrics.tasks_completed,
                                          metrics.tasks_failed));
    results.push_back(check_latency(metrics.latency_p95_ms,
                                     metrics.latency_p99_ms));
    results.push_back(check_utilization(metrics.active_threads,
                                         metrics.total_threads));

    // Run custom checks (snapshot under lock, execute outside)
    std::vector<std::function<HealthCheckResult()>> checks;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        checks.reserve(custom_checks_.size());
        for (auto& [name, check] : custom_checks_) {
            checks.push_back(check);
        }
    }
    for (auto& check : checks) {
        results.push_back(check());
    }

    return results;
}

HealthStatus HealthChecker::overall_status(
    const std::vector<HealthCheckResult>& results) {
    HealthStatus worst = HealthStatus::Healthy;
    for (auto& r : results) {
        if (r.status == HealthStatus::Unhealthy) return HealthStatus::Unhealthy;
        if (r.status == HealthStatus::Degraded) worst = HealthStatus::Degraded;
    }
    return worst;
}

std::string HealthChecker::report(const SystemMetrics& metrics) const {
    auto results = evaluate(metrics);
    auto status = overall_status(results);

    // Pre-estimate capacity to avoid reallocations
    std::string out;
    out.reserve(256 + results.size() * 80);
    out += "Health Report: ";
    out += health_status_str(status);
    out += "\n----------------------------------------\n";
    for (auto& r : results) {
        out += "  [";
        out += health_status_str(r.status);
        out += "] ";
        out += r.name;
        out += ": ";
        out += r.message;
        out += '\n';
    }
    out += "----------------------------------------\n";
    return out;
}

void HealthChecker::add_custom_check(const std::string& name,
                                      std::function<HealthCheckResult()> check) {
    std::lock_guard<std::mutex> lock(mtx_);
    custom_checks_.emplace_back(name, std::move(check));
}

void HealthChecker::remove_custom_check(const std::string& name) {
    std::lock_guard<std::mutex> lock(mtx_);
    custom_checks_.erase(
        std::remove_if(custom_checks_.begin(), custom_checks_.end(),
                       [&name](auto& p) { return p.first == name; }),
        custom_checks_.end());
}

size_t HealthChecker::custom_check_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return custom_checks_.size();
}

} // namespace titanqueue
