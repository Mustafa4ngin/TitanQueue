#include <titanqueue/histogram.hpp>

namespace titanqueue {

Histogram::Histogram(double min_value, double max_value, size_t num_buckets) {
    double step = (max_value - min_value) / static_cast<double>(num_buckets);
    bounds_.reserve(num_buckets + 1);
    for (size_t i = 0; i <= num_buckets; ++i) {
        bounds_.push_back(min_value + step * i);
    }
    counts_.resize(num_buckets + 2, 0); // +2 for underflow and overflow
}

std::unique_ptr<Histogram> Histogram::exponential(double base, double factor, size_t num_buckets) {
    // Find the max value for the last bucket
    double max_val = base;
    for (size_t i = 1; i < num_buckets; ++i) max_val *= factor;

    auto h = std::make_unique<Histogram>(0, max_val, 1);
    h->bounds_.clear();
    h->counts_.clear();

    h->bounds_.push_back(0);
    double val = base;
    for (size_t i = 0; i < num_buckets; ++i) {
        h->bounds_.push_back(val);
        val *= factor;
    }
    h->counts_.resize(num_buckets + 2, 0);
    return h;
}

size_t Histogram::find_bucket(double value) const {
    if (bounds_.size() < 2) return 0;
    if (value < bounds_.front()) return 0; // underflow
    // Binary search: O(log N) instead of O(N) linear scan
    auto it = std::lower_bound(bounds_.begin(), bounds_.end(), value);
    if (it == bounds_.end()) return counts_.size() - 1; // overflow
    return static_cast<size_t>(it - bounds_.begin());
}

void Histogram::record(double value) {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t idx = find_bucket(value);
    counts_[idx]++;
    total_++;
    sum_ += value;
    sum_sq_ += value * value;
    if (value < min_) min_ = value;
    if (value > max_) max_ = value;
}

void Histogram::record_ms(Duration d) {
    double ms = std::chrono::duration<double, std::milli>(d).count();
    record(ms);
}

uint64_t Histogram::bucket_count(size_t bucket_idx) const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (bucket_idx >= counts_.size()) return 0;
    return counts_[bucket_idx];
}

std::vector<uint64_t> Histogram::counts() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return counts_;
}

std::vector<double> Histogram::boundaries() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return bounds_;
}

uint64_t Histogram::total_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return total_;
}

double Histogram::sum() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return sum_;
}

double Histogram::min() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return min_;
}

double Histogram::max() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return max_;
}

double Histogram::mean() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (total_ == 0) return 0;
    return sum_ / total_;
}

double Histogram::percentile(double p) const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (total_ == 0) return 0;

    double target = (p / 100.0) * total_;
    uint64_t cumulative = 0;

    for (size_t i = 0; i < counts_.size(); ++i) {
        cumulative += counts_[i];
        if (static_cast<double>(cumulative) >= target) {
            // Estimate value within this bucket using linear interpolation
            if (i == 0) return (bounds_.empty() ? 0 : bounds_.front());
            if (i >= bounds_.size()) return (bounds_.empty() ? 0 : bounds_.back());

            double lo = (i > 0 && i - 1 < bounds_.size()) ? bounds_[i - 1] : 0;
            double hi = (i < bounds_.size()) ? bounds_[i] : lo;
            double frac = (counts_[i] > 0)
                ? static_cast<double>(target - (cumulative - counts_[i])) / counts_[i]
                : 0.5;
            return lo + frac * (hi - lo);
        }
    }
    return bounds_.empty() ? 0 : bounds_.back();
}

double Histogram::stddev() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (total_ < 2) return 0;
    double mean_val = sum_ / total_;
    double variance = (sum_sq_ / total_) - (mean_val * mean_val);
    return (variance > 0) ? std::sqrt(variance) : 0;
}

size_t Histogram::num_buckets() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return counts_.size();
}

void Histogram::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    std::fill(counts_.begin(), counts_.end(), 0);
    total_ = 0;
    sum_ = 0;
    sum_sq_ = 0;
    min_ = std::numeric_limits<double>::max();
    max_ = std::numeric_limits<double>::lowest();
}

void Histogram::merge(const Histogram& other) {
    // Use std::scoped_lock to acquire both mutexes atomically (deadlock-free)
    std::scoped_lock lock(mtx_, other.mtx_);
    if (counts_.size() != other.counts_.size()) return;
    for (size_t i = 0; i < counts_.size(); ++i) {
        counts_[i] += other.counts_[i];
    }
    total_ += other.total_;
    sum_ += other.sum_;
    sum_sq_ += other.sum_sq_;
    if (other.min_ < min_) min_ = other.min_;
    if (other.max_ > max_) max_ = other.max_;
}

} // namespace titanqueue
