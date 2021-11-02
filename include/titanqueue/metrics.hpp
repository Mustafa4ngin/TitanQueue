#pragma once
#include "common.hpp"
#include "histogram.hpp"
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <string>
#include <atomic>
#include <memory>
#include <vector>
#include <sstream>

namespace titanqueue {

/// Centralized metrics collection for all TitanQueue components.
/// Thread-safe counters, gauges, and histograms.
class MetricsCollector {
public:
    static MetricsCollector& instance();

    /// Increment a counter by 1 (or delta).
    void increment(const std::string& name, uint64_t delta = 1);

    /// Get a counter value.
    uint64_t counter(const std::string& name) const;

    /// Set a gauge value.
    void set_gauge(const std::string& name, double value);

    /// Get a gauge value.
    double gauge(const std::string& name) const;

    /// Record a value in a named histogram (created on first use).
    void record_histogram(const std::string& name, double value);

    /// Get histogram percentiles as a formatted string.
    std::string histogram_summary(const std::string& name) const;

    /// Get all counter names.
    std::vector<std::string> counter_names() const;

    /// Get all gauge names.
    std::vector<std::string> gauge_names() const;

    /// Get all histogram names.
    std::vector<std::string> histogram_names() const;

    /// Export all metrics as JSON.
    std::string to_json() const;

    /// Reset all metrics.
    void reset();

    /// Scoped timer that records elapsed time in a histogram on destruction.
    class ScopedTimer {
    public:
        ScopedTimer(MetricsCollector& collector, const std::string& histogram_name);
        ~ScopedTimer();

        ScopedTimer(const ScopedTimer&) = delete;
        ScopedTimer& operator=(const ScopedTimer&) = delete;

        /// Get elapsed time so far (without stopping).
        Duration elapsed() const;

    private:
        MetricsCollector& collector_;
        std::string name_;
        TimePoint start_;
    };

    ScopedTimer timer(const std::string& histogram_name);

private:
    MetricsCollector() = default;

    mutable std::shared_mutex mtx_;
    std::unordered_map<std::string, std::atomic<uint64_t>*> counters_;
    std::unordered_map<std::string, double> gauges_;
    std::unordered_map<std::string, std::unique_ptr<Histogram>> histograms_;

    // Prevent memory leaks for atomics
    std::vector<std::unique_ptr<std::atomic<uint64_t>>> counter_storage_;
};

} // namespace titanqueue
