#include <titanqueue/metrics.hpp>
#include <iomanip>

namespace titanqueue {

MetricsCollector& MetricsCollector::instance() {
    static MetricsCollector inst;
    return inst;
}

void MetricsCollector::increment(const std::string& name, uint64_t delta) {
    // Fast path: read-only lock for existing counters (most calls)
    {
        std::shared_lock<std::shared_mutex> rlock(mtx_);
        auto it = counters_.find(name);
        if (it != counters_.end()) {
            it->second->fetch_add(delta);
            return;
        }
    }
    // Slow path: exclusive lock to create new counter (rare)
    std::unique_lock<std::shared_mutex> wlock(mtx_);
    auto it = counters_.find(name);
    if (it == counters_.end()) {
        counter_storage_.push_back(std::make_unique<std::atomic<uint64_t>>(0));
        counters_[name] = counter_storage_.back().get();
        it = counters_.find(name);
    }
    it->second->fetch_add(delta);
}

uint64_t MetricsCollector::counter(const std::string& name) const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    auto it = counters_.find(name);
    if (it == counters_.end()) return 0;
    return it->second->load();
}

void MetricsCollector::set_gauge(const std::string& name, double value) {
    std::unique_lock<std::shared_mutex> wlock(mtx_);
    gauges_[name] = value;
}

double MetricsCollector::gauge(const std::string& name) const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    auto it = gauges_.find(name);
    return (it != gauges_.end()) ? it->second : 0.0;
}

void MetricsCollector::record_histogram(const std::string& name, double value) {
    // Fast path: existing histogram (shared lock for concurrent reads)
    {
        std::shared_lock<std::shared_mutex> rlock(mtx_);
        auto it = histograms_.find(name);
        if (it != histograms_.end()) {
            it->second->record(value);
            return;
        }
    }
    // Slow path: create new histogram under exclusive lock
    std::unique_lock<std::shared_mutex> wlock(mtx_);
    auto it = histograms_.find(name);
    if (it == histograms_.end()) {
        histograms_[name] = std::make_unique<Histogram>(0, 10000, 100);
        it = histograms_.find(name);
    }
    it->second->record(value);
}

std::string MetricsCollector::histogram_summary(const std::string& name) const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    auto it = histograms_.find(name);
    if (it == histograms_.end()) return "{}";
    auto& h = *it->second;
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{\"count\":" << h.total_count()
       << ",\"mean\":" << h.mean()
       << ",\"p50\":" << h.p50()
       << ",\"p90\":" << h.p90()
       << ",\"p99\":" << h.p99() << "}";
    return ss.str();
}

std::vector<std::string> MetricsCollector::counter_names() const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    std::vector<std::string> names;
    for (auto& [k, _] : counters_) names.push_back(k);
    return names;
}

std::vector<std::string> MetricsCollector::gauge_names() const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    std::vector<std::string> names;
    for (auto& [k, _] : gauges_) names.push_back(k);
    return names;
}

std::vector<std::string> MetricsCollector::histogram_names() const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    std::vector<std::string> names;
    for (auto& [k, _] : histograms_) names.push_back(k);
    return names;
}

std::string MetricsCollector::to_json() const {
    std::shared_lock<std::shared_mutex> rlock(mtx_);
    std::ostringstream ss;
    ss << "{\"counters\":{";
    size_t i = 0;
    for (auto& [k, v] : counters_) {
        ss << "\"" << k << "\":" << v->load();
        if (++i < counters_.size()) ss << ",";
    }
    ss << "},\"gauges\":{";
    i = 0;
    for (auto& [k, v] : gauges_) {
        ss << std::fixed << std::setprecision(3);
        ss << "\"" << k << "\":" << v;
        if (++i < gauges_.size()) ss << ",";
    }
    ss << "},\"histograms\":{";
    i = 0;
    for (auto& [k, h] : histograms_) {
        ss << std::fixed << std::setprecision(2);
        ss << "\"" << k << "\":{\"count\":" << h->total_count()
           << ",\"mean\":" << h->mean()
           << ",\"p50\":" << h->p50()
           << ",\"p99\":" << h->p99() << "}";
        if (++i < histograms_.size()) ss << ",";
    }
    ss << "}}";
    return ss.str();
}

void MetricsCollector::reset() {
    std::unique_lock<std::shared_mutex> wlock(mtx_);
    for (auto& [_, v] : counters_) v->store(0);
    gauges_.clear();
    histograms_.clear();
}

// --- ScopedTimer ---

MetricsCollector::ScopedTimer::ScopedTimer(
    MetricsCollector& collector, const std::string& histogram_name)
    : collector_(collector), name_(histogram_name), start_(Clock::now()) {}

MetricsCollector::ScopedTimer::~ScopedTimer() {
    auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
    collector_.record_histogram(name_, ms);
}

Duration MetricsCollector::ScopedTimer::elapsed() const {
    return Clock::now() - start_;
}

MetricsCollector::ScopedTimer MetricsCollector::timer(const std::string& name) {
    return ScopedTimer(*this, name);
}

} // namespace titanqueue
