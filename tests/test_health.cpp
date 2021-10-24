#include "test_helpers.hpp"
#include <titanqueue/health.hpp>

using namespace titanqueue;

TITAN_TEST(Health, QueueDepthHealthy) {
    HealthChecker checker;
    auto r = checker.check_queue_depth(50);
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Healthy);
    TITAN_ASSERT(r.message.find("OK") != std::string::npos);
}

TITAN_TEST(Health, QueueDepthDegraded) {
    HealthChecker checker;
    auto r = checker.check_queue_depth(150);
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Degraded);
    TITAN_ASSERT(r.message.find("warning") != std::string::npos);
}

TITAN_TEST(Health, QueueDepthUnhealthy) {
    HealthChecker checker;
    auto r = checker.check_queue_depth(600);
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Unhealthy);
    TITAN_ASSERT(r.message.find("critical") != std::string::npos);
}

TITAN_TEST(Health, FailureRateHealthy) {
    HealthChecker checker;
    auto r = checker.check_failure_rate(100, 2); // 2% failure
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Healthy);
}

TITAN_TEST(Health, FailureRateDegraded) {
    HealthChecker checker;
    auto r = checker.check_failure_rate(90, 10); // ~10% failure
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Degraded);
}

TITAN_TEST(Health, FailureRateUnhealthy) {
    HealthChecker checker;
    auto r = checker.check_failure_rate(70, 30); // 30% failure
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Unhealthy);
}

TITAN_TEST(Health, LatencyHealthy) {
    HealthChecker checker;
    auto r = checker.check_latency(50.0, 80.0); // well within thresholds
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Healthy);
}

TITAN_TEST(Health, LatencyDegraded) {
    HealthChecker checker;
    auto r = checker.check_latency(120.0, 250.0); // p95 > warning threshold
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Degraded);
}

TITAN_TEST(Health, LatencyUnhealthy) {
    HealthChecker checker;
    auto r = checker.check_latency(600.0, 1200.0); // way beyond critical
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Unhealthy);
}

TITAN_TEST(Health, UtilizationHealthy) {
    HealthChecker checker;
    auto r = checker.check_utilization(3, 8); // 37.5%
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Healthy);
}

TITAN_TEST(Health, UtilizationDegraded) {
    HealthChecker checker;
    auto r = checker.check_utilization(7, 8); // 87.5%
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Degraded);
}

TITAN_TEST(Health, UtilizationUnhealthy) {
    HealthChecker checker;
    auto r = checker.check_utilization(8, 8); // 100%
    TITAN_ASSERT_TRUE(r.status == HealthStatus::Unhealthy);
}

TITAN_TEST(Health, EvaluateAllMetrics) {
    HealthChecker checker;
    HealthChecker::SystemMetrics metrics;
    metrics.queue_depth = 50;
    metrics.tasks_completed = 100;
    metrics.tasks_failed = 1;
    metrics.latency_p95_ms = 30.0;
    metrics.latency_p99_ms = 50.0;
    metrics.active_threads = 2;
    metrics.total_threads = 8;

    auto results = checker.evaluate(metrics);
    TITAN_ASSERT_EQ(results.size(), 4u);

    auto status = HealthChecker::overall_status(results);
    TITAN_ASSERT_TRUE(status == HealthStatus::Healthy);
}

TITAN_TEST(Health, OverallStatusWorstWins) {
    std::vector<HealthCheckResult> results;
    results.push_back({"a", HealthStatus::Healthy, "", 0, 0});
    results.push_back({"b", HealthStatus::Degraded, "", 0, 0});
    results.push_back({"c", HealthStatus::Healthy, "", 0, 0});
    TITAN_ASSERT_TRUE(HealthChecker::overall_status(results) == HealthStatus::Degraded);

    results.push_back({"d", HealthStatus::Unhealthy, "", 0, 0});
    TITAN_ASSERT_TRUE(HealthChecker::overall_status(results) == HealthStatus::Unhealthy);
}

TITAN_TEST(Health, CustomThresholds) {
    HealthThresholds t;
    t.queue_depth_warning = 10;
    t.queue_depth_critical = 20;
    HealthChecker checker(t);

    auto r1 = checker.check_queue_depth(5);
    TITAN_ASSERT_TRUE(r1.status == HealthStatus::Healthy);

    auto r2 = checker.check_queue_depth(15);
    TITAN_ASSERT_TRUE(r2.status == HealthStatus::Degraded);

    auto r3 = checker.check_queue_depth(25);
    TITAN_ASSERT_TRUE(r3.status == HealthStatus::Unhealthy);
}

TITAN_TEST(Health, CustomCheck) {
    HealthChecker checker;
    checker.add_custom_check("disk_space", []() -> HealthCheckResult {
        return {"disk_space", HealthStatus::Degraded, "80% used", 80, 70};
    });

    TITAN_ASSERT_EQ(checker.custom_check_count(), 1u);

    HealthChecker::SystemMetrics metrics{};
    metrics.total_threads = 4;
    auto results = checker.evaluate(metrics);
    TITAN_ASSERT_EQ(results.size(), 5u); // 4 built-in + 1 custom

    // Overall should be degraded due to custom check
    auto status = HealthChecker::overall_status(results);
    TITAN_ASSERT_TRUE(status == HealthStatus::Degraded);

    checker.remove_custom_check("disk_space");
    TITAN_ASSERT_EQ(checker.custom_check_count(), 0u);
}

TITAN_TEST(Health, ReportOutput) {
    HealthChecker checker;
    HealthChecker::SystemMetrics metrics;
    metrics.queue_depth = 50;
    metrics.tasks_completed = 95;
    metrics.tasks_failed = 5;
    metrics.latency_p95_ms = 30.0;
    metrics.latency_p99_ms = 50.0;
    metrics.active_threads = 2;
    metrics.total_threads = 4;

    auto report = checker.report(metrics);
    TITAN_ASSERT(report.find("Health Report") != std::string::npos);
    TITAN_ASSERT(report.find("queue_depth") != std::string::npos);
    TITAN_ASSERT(report.find("failure_rate") != std::string::npos);
}

TITAN_TEST(Health, HealthStatusStrings) {
    TITAN_ASSERT_EQ(std::string(health_status_str(HealthStatus::Healthy)), "Healthy");
    TITAN_ASSERT_EQ(std::string(health_status_str(HealthStatus::Degraded)), "Degraded");
    TITAN_ASSERT_EQ(std::string(health_status_str(HealthStatus::Unhealthy)), "Unhealthy");
}
