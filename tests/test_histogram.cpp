#include "test_helpers.hpp"
#include <titanqueue/histogram.hpp>
#include <thread>

using namespace titanqueue;

TITAN_TEST(Histogram, BasicRecord) {
    Histogram h(0, 100, 10);
    h.record(50);
    h.record(75);
    TITAN_ASSERT_EQ(h.total_count(), 2u);
}

TITAN_TEST(Histogram, MinMax) {
    Histogram h(0, 100, 10);
    h.record(10);
    h.record(90);
    h.record(50);
    TITAN_ASSERT_NEAR(h.min(), 10.0, 0.01);
    TITAN_ASSERT_NEAR(h.max(), 90.0, 0.01);
}

TITAN_TEST(Histogram, Mean) {
    Histogram h(0, 100, 10);
    h.record(10);
    h.record(20);
    h.record(30);
    TITAN_ASSERT_NEAR(h.mean(), 20.0, 0.01);
}

TITAN_TEST(Histogram, Sum) {
    Histogram h(0, 100, 10);
    h.record(10);
    h.record(20);
    TITAN_ASSERT_NEAR(h.sum(), 30.0, 0.01);
}

TITAN_TEST(Histogram, Percentiles) {
    Histogram h(0, 100, 100);
    for (int i = 1; i <= 100; ++i) {
        h.record(static_cast<double>(i));
    }
    // Approximate percentiles
    TITAN_ASSERT_NEAR(h.p50(), 50.0, 5.0);
    TITAN_ASSERT_NEAR(h.p90(), 90.0, 5.0);
    TITAN_ASSERT_NEAR(h.p99(), 99.0, 5.0);
}

TITAN_TEST(Histogram, ExponentialBuckets) {
    auto h = Histogram::exponential(1.0, 2.0, 10);
    // Buckets: 0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512
    h->record(0.5);
    h->record(3.0);
    h->record(100.0);
    TITAN_ASSERT_EQ(h->total_count(), 3u);
}

TITAN_TEST(Histogram, Reset) {
    Histogram h(0, 100, 10);
    h.record(50);
    h.record(75);
    h.reset();
    TITAN_ASSERT_EQ(h.total_count(), 0u);
    TITAN_ASSERT_NEAR(h.sum(), 0.0, 0.01);
}

TITAN_TEST(Histogram, Merge) {
    Histogram h1(0, 100, 10);
    Histogram h2(0, 100, 10);
    h1.record(10);
    h1.record(20);
    h2.record(30);
    h2.record(40);

    h1.merge(h2);
    TITAN_ASSERT_EQ(h1.total_count(), 4u);
    TITAN_ASSERT_NEAR(h1.sum(), 100.0, 0.01);
}

TITAN_TEST(Histogram, Boundaries) {
    Histogram h(0, 100, 5);
    auto b = h.boundaries();
    TITAN_ASSERT_EQ(b.size(), 6u); // 5 buckets = 6 boundaries
    TITAN_ASSERT_NEAR(b[0], 0.0, 0.01);
    TITAN_ASSERT_NEAR(b[5], 100.0, 0.01);
}

TITAN_TEST(Histogram, RecordDuration) {
    Histogram h(0, 1000, 100);
    h.record_ms(std::chrono::milliseconds(50));
    h.record_ms(std::chrono::milliseconds(100));
    TITAN_ASSERT_EQ(h.total_count(), 2u);
    TITAN_ASSERT_NEAR(h.sum(), 150.0, 1.0);
}

TITAN_TEST(Histogram, Stddev) {
    Histogram h(0, 100, 50);
    for (int i = 0; i < 100; ++i) h.record(50.0);
    TITAN_ASSERT_NEAR(h.stddev(), 0.0, 0.01);

    Histogram h2(0, 100, 50);
    h2.record(0);
    h2.record(100);
    TITAN_ASSERT_GT(h2.stddev(), 0.0);
}

TITAN_TEST(Histogram, ConcurrentRecord) {
    Histogram h(0, 1000, 100);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&h, t]() {
            for (int i = 0; i < 250; ++i) {
                h.record(static_cast<double>(t * 250 + i));
            }
        });
    }
    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(h.total_count(), 1000u);
}

TITAN_TEST(Histogram, EmptyStats) {
    Histogram h(0, 100, 10);
    TITAN_ASSERT_NEAR(h.mean(), 0.0, 0.01);
    TITAN_ASSERT_NEAR(h.stddev(), 0.0, 0.01);
    TITAN_ASSERT_NEAR(h.p50(), 0.0, 0.01);
}
