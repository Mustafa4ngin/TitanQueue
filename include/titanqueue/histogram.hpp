#pragma once
#include "common.hpp"
#include <vector>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <limits>

namespace titanqueue {

/// Fixed-bucket histogram for tracking execution time distributions.
/// Thread-safe for concurrent recording.
class Histogram {
public:
    /// Create histogram with linear buckets.
    /// @param min_value Lower bound
    /// @param max_value Upper bound
    /// @param num_buckets Number of buckets between min and max
    Histogram(double min_value, double max_value, size_t num_buckets);

    /// Create histogram with exponential buckets (good for latency).
    /// Buckets: base, base*factor, base*factor^2, ...
    static std::unique_ptr<Histogram> exponential(double base, double factor, size_t num_buckets);

    /// Record a value.
    void record(double value);

    /// Record a duration in milliseconds.
    void record_ms(Duration d);

    /// Get the count in a specific bucket.
    uint64_t bucket_count(size_t bucket_idx) const;

    /// Get all bucket counts.
    std::vector<uint64_t> counts() const;

    /// Get bucket boundaries.
    std::vector<double> boundaries() const;

    /// Total number of recorded values.
    uint64_t total_count() const;

    /// Sum of all recorded values.
    double sum() const;

    /// Minimum recorded value.
    double min() const;

    /// Maximum recorded value.
    double max() const;

    /// Arithmetic mean.
    double mean() const;

    /// Estimate a percentile (0-100). Uses linear interpolation.
    double percentile(double p) const;

    /// Convenience: p50, p90, p95, p99.
    double p50() const { return percentile(50); }
    double p90() const { return percentile(90); }
    double p95() const { return percentile(95); }
    double p99() const { return percentile(99); }

    /// Standard deviation (approximate from histogram).
    double stddev() const;

    /// Number of buckets.
    size_t num_buckets() const;

    /// Reset all counts.
    void reset();

    /// Merge another histogram's data into this one.
    void merge(const Histogram& other);

private:
    size_t find_bucket(double value) const;

    std::vector<double> bounds_;
    std::vector<uint64_t> counts_;
    mutable std::mutex mtx_;
    uint64_t total_ = 0;
    double sum_ = 0;
    double sum_sq_ = 0;
    double min_ = std::numeric_limits<double>::max();
    double max_ = std::numeric_limits<double>::lowest();
};

} // namespace titanqueue
