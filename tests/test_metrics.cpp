#include "test_helpers.hpp"
#include <titanqueue/metrics.hpp>
#include <thread>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Metrics, CounterIncrement) {
    auto& m = MetricsCollector::instance();
    m.reset();
    m.increment("test.counter");
    m.increment("test.counter");
    m.increment("test.counter", 3);
    TITAN_ASSERT_EQ(m.counter("test.counter"), 5u);
}

TITAN_TEST(Metrics, CounterDefault) {
    auto& m = MetricsCollector::instance();
    TITAN_ASSERT_EQ(m.counter("nonexistent"), 0u);
}

TITAN_TEST(Metrics, GaugeSetGet) {
    auto& m = MetricsCollector::instance();
    m.reset();
    m.set_gauge("cpu.usage", 75.5);
    TITAN_ASSERT_NEAR(m.gauge("cpu.usage"), 75.5, 0.01);
}

TITAN_TEST(Metrics, HistogramRecord) {
    auto& m = MetricsCollector::instance();
    m.reset();
    m.record_histogram("latency", 10.0);
    m.record_histogram("latency", 20.0);
    m.record_histogram("latency", 30.0);

    auto summary = m.histogram_summary("latency");
    TITAN_ASSERT(summary.find("\"count\":3") != std::string::npos);
}

TITAN_TEST(Metrics, ScopedTimer) {
    auto& m = MetricsCollector::instance();
    m.reset();
    {
        auto timer = m.timer("test.duration");
        std::this_thread::sleep_for(milliseconds(10));
    }
    auto summary = m.histogram_summary("test.duration");
    TITAN_ASSERT(summary.find("\"count\":1") != std::string::npos);
}

TITAN_TEST(Metrics, CounterNames) {
    auto& m = MetricsCollector::instance();
    m.reset();
    m.increment("a.counter.test");
    m.increment("b.counter.test");
    auto names = m.counter_names();
    TITAN_ASSERT_GE(names.size(), 2u);
}

TITAN_TEST(Metrics, ToJson) {
    auto& m = MetricsCollector::instance();
    m.reset();
    m.increment("requests");
    m.set_gauge("memory_mb", 256.0);
    m.record_histogram("duration", 50.0);

    auto json = m.to_json();
    TITAN_ASSERT(json.find("\"counters\":{") != std::string::npos);
    TITAN_ASSERT(json.find("\"gauges\":{") != std::string::npos);
    TITAN_ASSERT(json.find("\"histograms\":{") != std::string::npos);
}

TITAN_TEST(Metrics, Reset) {
    auto& m = MetricsCollector::instance();
    m.increment("x");
    m.set_gauge("y", 1.0);
    m.record_histogram("z", 1.0);
    m.reset();
    TITAN_ASSERT_EQ(m.counter("x"), 0u);
    TITAN_ASSERT_EQ(m.gauge_names().size(), 0u);
    TITAN_ASSERT_EQ(m.histogram_names().size(), 0u);
}

TITAN_TEST(Metrics, ConcurrentIncrements) {
    auto& m = MetricsCollector::instance();
    m.reset();

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&]() {
            for (int j = 0; j < 100; ++j) {
                m.increment("concurrent.counter");
            }
        });
    }
    for (auto& t : threads) t.join();

    TITAN_ASSERT_EQ(m.counter("concurrent.counter"), 400u);
}

TITAN_TEST(Metrics, TimerElapsed) {
    auto& m = MetricsCollector::instance();
    auto timer = m.timer("elapsed_test");
    std::this_thread::sleep_for(milliseconds(10));
    auto elapsed = timer.elapsed();
    auto ms = std::chrono::duration_cast<milliseconds>(elapsed).count();
    TITAN_ASSERT_GE(ms, 5);
}
