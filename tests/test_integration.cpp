#include "test_helpers.hpp"
#include <titanqueue/scheduler.hpp>
#include <titanqueue/pipeline.hpp>
#include <titanqueue/cache.hpp>
#include <titanqueue/retry.hpp>
#include <titanqueue/monitor.hpp>
#include <titanqueue/exporter.hpp>
#include <titanqueue/barrier.hpp>
#include <titanqueue/resource.hpp>
#include <titanqueue/future.hpp>
#include <titanqueue/priority_queue.hpp>
#include <titanqueue/watchdog.hpp>
#include <titanqueue/circuit_breaker.hpp>
#include <titanqueue/rate_limiter.hpp>
#include <titanqueue/metrics.hpp>
#include <titanqueue/task_group.hpp>
#include <titanqueue/cron.hpp>
#include <titanqueue/bulkhead.hpp>
#include <titanqueue/drain.hpp>
#include <titanqueue/hooks.hpp>
#include <titanqueue/affinity.hpp>
#include <titanqueue/timeline.hpp>
#include <titanqueue/health.hpp>
#include <atomic>
#include <thread>
#include <numeric>
#include <cmath>
#include <set>

using namespace titanqueue;

TITAN_TEST(Integration, SchedulerWithMonitor) {
    Scheduler sched(2);
    ExecutionMonitor monitor;

    auto t1 = sched.add_task("fetch", [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return std::any(std::string("data"));
    });
    auto t2 = sched.add_task("process", [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return std::any(42);
    });
    auto t3 = sched.add_task("store", [&] {
        return std::any{};
    });

    sched.add_dependency(t2, t1);
    sched.add_dependency(t3, t2);

    monitor.record_enqueue(t1, "fetch");
    monitor.record_enqueue(t2, "process");
    monitor.record_enqueue(t3, "store");

    sched.execute();

    for (auto& info : sched.all_task_info()) {
        monitor.record_start(info.id);
        monitor.record_finish(info.id, info.state);
    }

    auto summary = monitor.summary();
    TITAN_ASSERT_EQ(summary.total_tasks, 3u);
    TITAN_ASSERT_EQ(summary.completed, 3u);
}

TITAN_TEST(Integration, PipelineToScheduler) {
    PipelineBuilder pb;
    std::atomic<int> result{0};

    pb.chain({"init", "compute", "finalize"}, {
        [&] { result = 10; return std::any{}; },
        [&] { result = result.load() * 2; return std::any{}; },
        [&] { result = result.load() + 5; return std::any{}; }
    });

    Scheduler sched(2);
    auto tasks = pb.build_tasks();
    auto graph = pb.build_graph();

    for (auto& [name, desc] : tasks) {
        sched.add_task(std::move(desc));
    }

    for (auto& edge : pb.dependencies()) {
        sched.add_dependency(pb.stage_id(edge.to), pb.stage_id(edge.from));
    }

    sched.execute();
    TITAN_ASSERT_EQ(result.load(), 25); // 10*2+5
}

TITAN_TEST(Integration, DiamondWithCache) {
    ResultCache cache(100);
    Scheduler sched(4);
    std::atomic<int> compute_count{0};

    auto fetch = sched.add_task("fetch", [&] {
        compute_count.fetch_add(1);
        return std::any(100);
    });

    auto transform_a = sched.add_task("transform_a", [&] {
        compute_count.fetch_add(1);
        return std::any(200);
    });

    auto transform_b = sched.add_task("transform_b", [&] {
        compute_count.fetch_add(1);
        return std::any(300);
    });

    auto merge = sched.add_task("merge", [&] {
        compute_count.fetch_add(1);
        return std::any(500);
    });

    sched.add_dependency(transform_a, fetch);
    sched.add_dependency(transform_b, fetch);
    sched.add_dependency(merge, transform_a);
    sched.add_dependency(merge, transform_b);

    cache.register_dependency(transform_a, fetch);
    cache.register_dependency(transform_b, fetch);
    cache.register_dependency(merge, transform_a);
    cache.register_dependency(merge, transform_b);

    sched.execute();
    TITAN_ASSERT_EQ(compute_count.load(), 4);

    // Cache results
    cache.put(fetch, sched.task_result(fetch));
    cache.put(transform_a, sched.task_result(transform_a));
    cache.put(transform_b, sched.task_result(transform_b));
    cache.put(merge, sched.task_result(merge));

    // Invalidate fetch -> cascades to all
    cache.invalidate_cascade(fetch);
    TITAN_ASSERT_FALSE(cache.has(transform_a));
    TITAN_ASSERT_FALSE(cache.has(merge));
}

TITAN_TEST(Integration, RetryWithScheduler) {
    std::atomic<int> global_attempt{0};

    RetryEngine engine(RetryPolicy::fixed(5, std::chrono::milliseconds(1)));
    int result = engine.execute([&]() -> int {
        int count = global_attempt.fetch_add(1);
        if (count < 2) throw std::runtime_error("transient");
        return 42;
    });

    TITAN_ASSERT_EQ(result, 42);
    TITAN_ASSERT_EQ(engine.last_stats().total_attempts, 3);
}

TITAN_TEST(Integration, ResourceLimitedExecution) {
    ResourceLimiter limiter;
    limiter.register_resource("db", 2);

    Scheduler sched(4);
    std::atomic<int> max_concurrent{0};
    std::atomic<int> current{0};

    for (int i = 0; i < 8; ++i) {
        sched.add_task("db_op_" + std::to_string(i), [&] {
            ResourceGuard guard(limiter, "db");
            int c = current.fetch_add(1) + 1;
            int prev = max_concurrent.load();
            while (c > prev && !max_concurrent.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            current.fetch_sub(1);
            return std::any{};
        });
    }

    sched.execute();
    TITAN_ASSERT_LE(max_concurrent.load(), 2);
}

TITAN_TEST(Integration, ExportAfterExecution) {
    Scheduler sched(2);
    auto t1 = sched.add_task("a", [] { return std::any{}; });
    auto t2 = sched.add_task("b", [] { return std::any{}; });
    sched.add_dependency(t2, t1);
    sched.execute();

    std::unordered_map<TaskId, TaskState> states;
    for (auto& info : sched.all_task_info()) {
        states[info.id] = info.state;
    }

    DotExporter dot_exp;
    auto dot = dot_exp.export_graph_with_state(sched.graph(), states);
    TITAN_ASSERT(dot.find("digraph") != std::string::npos);
    TITAN_ASSERT(dot.find("#90EE90") != std::string::npos);

    JsonExporter json_exp;
    auto json = json_exp.export_graph_with_state(sched.graph(), states);
    TITAN_ASSERT(json.find("Completed") != std::string::npos);
}

TITAN_TEST(Integration, FutureWithThreadPool) {
    ThreadPool pool(4);
    std::vector<TitanPromise<int>> promises(10);
    std::vector<TitanFuture<int>> futures;

    for (auto& p : promises) futures.push_back(p.get_future());

    for (int i = 0; i < 10; ++i) {
        pool.submit_void([&promises, i]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(i));
            promises[i].set_value(i * i);
        });
    }

    auto all = when_all(futures);
    auto results = all.get();
    TITAN_ASSERT_EQ(results.size(), 10u);
    for (int i = 0; i < 10; ++i) {
        TITAN_ASSERT_EQ(results[i], i * i);
    }
}

TITAN_TEST(Integration, LargeParallelDAG) {
    Scheduler sched(4);
    std::atomic<int> sum{0};
    constexpr int LAYERS = 5;
    constexpr int WIDTH = 10;

    std::vector<std::vector<TaskId>> layers(LAYERS);

    for (int l = 0; l < LAYERS; ++l) {
        for (int w = 0; w < WIDTH; ++w) {
            auto t = sched.add_task(
                "L" + std::to_string(l) + "_W" + std::to_string(w),
                [&sum] {
                    sum.fetch_add(1);
                    return std::any{};
                });
            layers[l].push_back(t);
        }
    }

    for (int l = 1; l < LAYERS; ++l) {
        for (int w = 0; w < WIDTH; ++w) {
            sched.add_dependency(layers[l][w], layers[l - 1][w]);
        }
    }

    sched.execute();
    TITAN_ASSERT_EQ(sum.load(), LAYERS * WIDTH);
    TITAN_ASSERT_EQ(sched.completed_count(), static_cast<size_t>(LAYERS * WIDTH));
}

TITAN_TEST(Integration, MapReducePipeline) {
    PipelineBuilder pb;
    std::atomic<int> mapped{0};
    std::atomic<int> reduced{0};

    pb.map_reduce("etl", 5,
        [&mapped] { mapped.fetch_add(1); return std::any{}; },
        [&reduced] { reduced.fetch_add(1); return std::any{}; }
    );

    Scheduler sched(4);
    auto tasks = pb.build_tasks();
    for (auto& [name, desc] : tasks) sched.add_task(std::move(desc));
    for (auto& edge : pb.dependencies()) {
        sched.add_dependency(pb.stage_id(edge.to), pb.stage_id(edge.from));
    }

    sched.execute();
    TITAN_ASSERT_EQ(mapped.load(), 5);
    TITAN_ASSERT_EQ(reduced.load(), 1);
}

TITAN_TEST(Integration, BarrierSynchronization) {
    Barrier barrier(4);
    CountdownLatch latch(4);
    std::atomic<int> phase1_count{0};
    std::atomic<int> phase2_count{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&]() {
            phase1_count.fetch_add(1);
            barrier.arrive_and_wait();
            TITAN_ASSERT_EQ(phase1_count.load(), 4);
            phase2_count.fetch_add(1);
            latch.count_down();
        });
    }

    latch.wait();
    TITAN_ASSERT_EQ(phase2_count.load(), 4);
    for (auto& t : threads) t.join();
}

TITAN_TEST(Integration, CacheHitRate) {
    ResultCache cache(100);
    cache.put(1, std::any(10));
    cache.put(2, std::any(20));
    cache.put(3, std::any(30));

    // 3 hits
    cache.get(1);
    cache.get(2);
    cache.get(3);
    // 2 misses
    cache.get(4);
    cache.get(5);

    auto stats = cache.stats();
    TITAN_ASSERT_EQ(stats.hits, 3u);
    TITAN_ASSERT_EQ(stats.misses, 2u);
    TITAN_ASSERT_NEAR(stats.hit_rate(), 0.6, 0.001);
}

TITAN_TEST(Integration, SchedulerFailFast) {
    SchedulerConfig cfg;
    cfg.num_threads = 2;
    cfg.failure_policy = FailurePolicy::FailFast;
    Scheduler sched(cfg);

    auto t1 = sched.add_task("fail_first", [] () -> std::any {
        throw std::runtime_error("boom");
    });
    auto t2 = sched.add_task("should_cancel", [] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        return std::any{};
    });

    sched.execute();
    TITAN_ASSERT_TRUE(sched.has_failures());
}

TITAN_TEST(Integration, EndToEndPipelineExport) {
    PipelineBuilder pb;
    pb.add_stage("read", [] { return std::any{}; });
    pb.fan_out("read", {"parse", "validate"}, {
        [] { return std::any{}; },
        [] { return std::any{}; }
    });
    pb.fan_in({"parse", "validate"}, "merge", [] { return std::any{}; });
    pb.add_stage_after("write", "merge", [] { return std::any{}; });

    auto graph = pb.build_graph();

    DotExporter dot_exp;
    auto dot = dot_exp.export_graph(graph);
    TITAN_ASSERT(dot.find("->") != std::string::npos);

    JsonExporter json_exp;
    auto json = json_exp.export_graph(graph);
    TITAN_ASSERT(json.find("\"nodes\"") != std::string::npos);
}

TITAN_TEST(Integration, PriorityQueueWithScheduler) {
    IndexedPriorityQueue<int> pq;
    std::vector<TaskId> order;

    for (int i = 1; i <= 10; ++i) {
        pq.push(static_cast<TaskId>(i), 100 - i * 10);
    }

    while (!pq.empty()) {
        auto [id, p] = pq.pop();
        order.push_back(id);
    }

    TITAN_ASSERT_EQ(order.size(), 10u);
    // Lowest priority value comes first (min-heap)
    TITAN_ASSERT_EQ(order[0], 10u);
}

TITAN_TEST(Integration, GraphTransformAndExport) {
    TaskGraph g;
    for (int i = 1; i <= 5; ++i)
        g.add_node_with_id(i, "n" + std::to_string(i));
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(1, 3); // redundant
    g.add_edge(3, 4);
    g.add_edge(4, 5);
    g.add_edge(1, 5); // redundant

    auto reduced = g.transitive_reduction();
    TITAN_ASSERT_LT(reduced.edge_count(), g.edge_count());

    DotExporter exp;
    auto dot = exp.export_graph(reduced);
    TITAN_ASSERT(dot.find("digraph") != std::string::npos);
}

TITAN_TEST(Integration, StressScheduler100Tasks) {
    Scheduler sched(4);
    std::atomic<int> counter{0};

    for (int i = 0; i < 100; ++i) {
        sched.add_task("t" + std::to_string(i), [&counter] {
            counter.fetch_add(1);
            return std::any{};
        });
    }
    sched.execute();
    TITAN_ASSERT_EQ(counter.load(), 100);
    TITAN_ASSERT_EQ(sched.completed_count(), 100u);
}

TITAN_TEST(Integration, OnceWithThreadPool) {
    ThreadPool pool(4);
    OnceFlag flag;
    std::atomic<int> init_count{0};

    std::vector<std::future<void>> futures;
    for (int i = 0; i < 20; ++i) {
        futures.push_back(pool.submit([&]() {
            flag.call_once([&]() { init_count.fetch_add(1); });
        }));
    }
    for (auto& f : futures) f.get();
    TITAN_ASSERT_EQ(init_count.load(), 1);
}

TITAN_TEST(Integration, SpinLockProtectedCounter) {
    SpinLock sl;
    int counter = 0;
    ThreadPool pool(4);

    std::vector<std::future<void>> futures;
    for (int i = 0; i < 100; ++i) {
        futures.push_back(pool.submit([&]() {
            for (int j = 0; j < 10; ++j) {
                sl.lock();
                ++counter;
                sl.unlock();
            }
        }));
    }
    for (auto& f : futures) f.get();
    TITAN_ASSERT_EQ(counter, 1000);
}

// ---- Advanced Integration Tests ----

TITAN_TEST(Integration, SchedulerWithWatchdogAndCircuitBreaker) {
    // Scheduler running tasks, with circuit breaker protecting a "service"
    CircuitBreakerConfig cb_cfg;
    cb_cfg.failure_threshold = 5;
    cb_cfg.reset_timeout = std::chrono::seconds(10);
    CircuitBreaker cb("service", cb_cfg);
    std::atomic<int> successful{0};

    Scheduler sched(2);
    for (int i = 0; i < 10; ++i) {
        sched.add_task("task_" + std::to_string(i), [&cb, &successful] {
            try {
                cb.execute([&]() { successful.fetch_add(1); return 1; });
            } catch (...) {}
            return std::any{};
        });
    }
    sched.execute();

    TITAN_ASSERT_EQ(sched.completed_count(), 10u);
    TITAN_ASSERT_EQ(successful.load(), 10);
    TITAN_ASSERT_TRUE(cb.state() == CircuitState::Closed);
}

TITAN_TEST(Integration, PipelineWithRateLimiterAndMetrics) {
    TokenBucketLimiter limiter(100.0, 10000.0); // fast enough for test
    auto& metrics = MetricsCollector::instance();
    metrics.reset();

    PipelineBuilder pb;
    std::atomic<int> stage_count{0};

    pb.chain({"fetch", "transform", "store"}, {
        [&] {
            limiter.acquire();
            metrics.increment("pipeline.fetch");
            stage_count.fetch_add(1);
            return std::any{};
        },
        [&] {
            limiter.acquire();
            metrics.increment("pipeline.transform");
            stage_count.fetch_add(1);
            return std::any{};
        },
        [&] {
            limiter.acquire();
            metrics.increment("pipeline.store");
            stage_count.fetch_add(1);
            return std::any{};
        }
    });

    Scheduler sched(2);
    auto tasks = pb.build_tasks();
    for (auto& [name, desc] : tasks) sched.add_task(std::move(desc));
    for (auto& edge : pb.dependencies()) {
        sched.add_dependency(pb.stage_id(edge.to), pb.stage_id(edge.from));
    }

    sched.execute();
    TITAN_ASSERT_EQ(stage_count.load(), 3);
    TITAN_ASSERT_EQ(metrics.counter("pipeline.fetch"), 1u);
    TITAN_ASSERT_EQ(metrics.counter("pipeline.transform"), 1u);
    TITAN_ASSERT_EQ(metrics.counter("pipeline.store"), 1u);
}

TITAN_TEST(Integration, TaskGroupWithCronScheduler) {
    TaskGroup group("cron_group");
    CronScheduler cron;
    std::atomic<int> run_count{0};

    for (TaskId id = 1; id <= 5; ++id) {
        group.add(id);
    }

    // Schedule jobs that mark tasks complete
    auto job_id = cron.schedule("marker", std::chrono::milliseconds(10), [&] {
        int c = run_count.fetch_add(1);
        if (c < 5) {
            group.mark_completed(static_cast<TaskId>(c + 1));
        }
    });

    cron.start();
    bool done = group.wait_for(std::chrono::milliseconds(500));
    cron.stop();

    TITAN_ASSERT_TRUE(done);
    TITAN_ASSERT_EQ(group.completed_count(), 5u);
    TITAN_ASSERT_TRUE(group.all_done());
}

TITAN_TEST(Integration, BulkheadWithDrainController) {
    Bulkhead bh;
    bh.create_partition("io", 3);
    DrainController dc;

    std::atomic<int> completed{0};
    ThreadPool pool(4);

    for (int i = 0; i < 10; ++i) {
        dc.task_started();
        pool.submit_void([&, i] {
            {
                BulkheadGuard guard(bh, "io");
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            completed.fetch_add(1);
            dc.task_finished();
        });
    }

    pool.wait_all();
    TITAN_ASSERT_EQ(completed.load(), 10);
    TITAN_ASSERT_EQ(dc.in_flight_count(), 0u);
}

TITAN_TEST(Integration, HooksWithTimeline) {
    HookRegistry hooks;
    Timeline timeline;

    hooks.on(HookEvent::BeforeExecute, [&](const HookContext& ctx) {
        timeline.record(ctx.task_id, EventType::Start);
    });
    hooks.on(HookEvent::AfterExecute, [&](const HookContext& ctx) {
        timeline.record(ctx.task_id, EventType::Complete);
    });
    hooks.on(HookEvent::OnFailure, [&](const HookContext& ctx) {
        timeline.record(ctx.task_id, EventType::Fail, ctx.error_message);
    });

    // Simulate task execution with hooks
    for (TaskId id = 1; id <= 5; ++id) {
        HookContext ctx;
        ctx.task_id = id;
        ctx.task_name = "task_" + std::to_string(id);

        hooks.fire(HookEvent::BeforeExecute, ctx);

        if (id == 3) {
            ctx.error_message = "simulated error";
            hooks.fire(HookEvent::OnFailure, ctx);
        } else {
            hooks.fire(HookEvent::AfterExecute, ctx);
        }
    }

    TITAN_ASSERT_EQ(timeline.size(), 10u); // 5 starts + 4 completes + 1 fail
    TITAN_ASSERT_EQ(timeline.count_by_type(EventType::Start), 5u);
    TITAN_ASSERT_EQ(timeline.count_by_type(EventType::Complete), 4u);
    TITAN_ASSERT_EQ(timeline.count_by_type(EventType::Fail), 1u);
}

TITAN_TEST(Integration, AffinityWithThreadPool) {
    AffinityPolicy policy(AffinityStrategy::RoundRobin, 4);
    ThreadPool pool(4);
    std::atomic<int> total{0};

    for (int i = 0; i < 100; ++i) {
        TaskId tid = static_cast<TaskId>(i + 1);
        size_t worker = policy.select_worker(tid, 4);
        (void)worker; // used for routing decision

        pool.submit_void([&total] {
            total.fetch_add(1);
        });
    }

    pool.wait_all();
    TITAN_ASSERT_EQ(total.load(), 100);

    auto stats = policy.stats();
    TITAN_ASSERT_EQ(stats.total_assignments, 100u);
}

TITAN_TEST(Integration, HealthCheckerWithSchedulerMetrics) {
    Scheduler sched(2);
    for (int i = 0; i < 20; ++i) {
        sched.add_task("t" + std::to_string(i), [] { return std::any{}; });
    }
    sched.execute();

    HealthChecker checker;
    HealthChecker::SystemMetrics metrics;
    metrics.queue_depth = 0; // all done
    metrics.tasks_completed = sched.completed_count();
    metrics.tasks_failed = sched.failed_count();
    metrics.latency_p95_ms = 10.0;
    metrics.latency_p99_ms = 20.0;
    metrics.active_threads = 0;
    metrics.total_threads = 2;

    auto results = checker.evaluate(metrics);
    auto status = HealthChecker::overall_status(results);
    TITAN_ASSERT_TRUE(status == HealthStatus::Healthy);
}

TITAN_TEST(Integration, RetryWithCircuitBreaker) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 10; // high threshold so we don't trip
    CircuitBreaker cb("retry_test", cfg);
    std::atomic<int> attempts{0};

    RetryEngine engine(RetryPolicy::fixed(5, std::chrono::milliseconds(1)));
    int result = engine.execute([&]() -> int {
        return cb.execute([&]() -> int {
            int a = attempts.fetch_add(1);
            if (a < 2) throw std::runtime_error("transient");
            return 42;
        });
    });

    TITAN_ASSERT_EQ(result, 42);
    TITAN_ASSERT_EQ(attempts.load(), 3);
    TITAN_ASSERT_TRUE(cb.state() == CircuitState::Closed);
}

TITAN_TEST(Integration, MonitorWithExportAndTimeline) {
    ExecutionMonitor monitor;
    Timeline timeline;

    // Record a workflow
    monitor.record_enqueue(1, "fetch");
    monitor.record_enqueue(2, "process");
    timeline.record(1, EventType::Enqueue);
    timeline.record(2, EventType::Enqueue);

    monitor.record_start(1);
    timeline.record(1, EventType::Start);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    monitor.record_finish(1, TaskState::Completed);
    timeline.record(1, EventType::Complete);

    monitor.record_start(2);
    timeline.record(2, EventType::Start);
    monitor.record_finish(2, TaskState::Completed);
    timeline.record(2, EventType::Complete);

    auto summary = monitor.summary();
    TITAN_ASSERT_EQ(summary.total_tasks, 2u);
    TITAN_ASSERT_EQ(summary.completed, 2u);

    TITAN_ASSERT_EQ(timeline.size(), 6u);
    TITAN_ASSERT_EQ(timeline.task_ids().size(), 2u);

    // Export both to verify they work together
    JsonExporter json_exp;
    auto json_summary = json_exp.export_monitor_summary(monitor);
    TITAN_ASSERT(json_summary.find("\"total_tasks\": 2") != std::string::npos);
}
