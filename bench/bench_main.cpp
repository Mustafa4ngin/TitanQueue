#include <titanqueue/thread_pool.hpp>
#include <titanqueue/graph.hpp>
#include <titanqueue/scheduler.hpp>
#include <titanqueue/priority_queue.hpp>
#include <titanqueue/cache.hpp>
#include <titanqueue/barrier.hpp>
#include <titanqueue/rate_limiter.hpp>
#include <titanqueue/circuit_breaker.hpp>
#include <titanqueue/histogram.hpp>
#include <titanqueue/backpressure.hpp>
#include <titanqueue/cron.hpp>
#include <titanqueue/metrics.hpp>
#include <titanqueue/affinity.hpp>
#include <titanqueue/timeline.hpp>
#include <titanqueue/health.hpp>
#include <titanqueue/hooks.hpp>
#include <titanqueue/drain.hpp>
#include <titanqueue/bulkhead.hpp>
#include <iostream>
#include <chrono>
#include <vector>
#include <atomic>
#include <iomanip>

using namespace titanqueue;
using namespace std::chrono;

struct BenchResult {
    std::string name;
    double total_ms;
    uint64_t ops;
    double ops_per_sec;
};

template <typename F>
BenchResult benchmark(const std::string& name, uint64_t ops, F&& fn) {
    auto start = high_resolution_clock::now();
    fn();
    auto end = high_resolution_clock::now();
    double ms = duration<double, std::milli>(end - start).count();
    return {name, ms, ops, ops * 1000.0 / ms};
}

void print_result(const BenchResult& r) {
    std::cout << std::left << std::setw(45) << r.name
              << std::right << std::setw(10) << std::fixed << std::setprecision(2)
              << r.total_ms << " ms"
              << std::setw(15) << static_cast<uint64_t>(r.ops_per_sec) << " ops/s"
              << "\n";
}

int main() {
    int bench_count = 0;
    std::cout << "========================================\n";
    std::cout << " TitanQueue Benchmarks (Expanded)\n";
    std::cout << "========================================\n\n";

    // Bench 1: ThreadPool throughput
    {
        constexpr int N = 10000;
        auto r = benchmark("ThreadPool submit+wait (" + std::to_string(N) + ")", N, [&] {
            ThreadPool pool(4);
            std::atomic<int> counter{0};
            for (int i = 0; i < N; ++i) {
                pool.submit_void([&counter]() { counter.fetch_add(1); });
            }
            pool.wait_all();
        });
        print_result(r); ++bench_count;
    }

    // Bench 2: Graph topological sort
    {
        constexpr int N = 1000;
        TaskGraph g;
        for (int i = 1; i <= N; ++i) g.add_node_with_id(i, "");
        for (int i = 1; i < N; ++i) g.add_edge(i, i + 1);

        auto r = benchmark("Graph topo sort (" + std::to_string(N) + " nodes)", 100, [&] {
            for (int i = 0; i < 100; ++i) {
                auto order = g.topological_sort();
                (void)order;
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 3: Graph topological levels
    {
        constexpr int N = 500;
        TaskGraph g;
        for (int i = 1; i <= N; ++i) g.add_node_with_id(i, "");
        g.add_node_with_id(N + 1, "sink");
        for (int i = 1; i <= N; ++i) g.add_edge(i, N + 1);

        auto r = benchmark("Graph topo levels (fan-in " + std::to_string(N) + ")", 100, [&] {
            for (int i = 0; i < 100; ++i) {
                auto levels = g.topological_levels();
                (void)levels;
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 4: Priority Queue operations
    {
        constexpr int N = 10000;
        auto r = benchmark("PriorityQueue push+pop (" + std::to_string(N) + ")", N * 2, [&] {
            IndexedPriorityQueue<int> pq;
            for (int i = 0; i < N; ++i) {
                pq.push(static_cast<TaskId>(i + 1), N - i);
            }
            while (!pq.empty()) pq.pop();
        });
        print_result(r); ++bench_count;
    }

    // Bench 5: Cache put+get
    {
        constexpr int N = 10000;
        auto r = benchmark("ResultCache put+get (" + std::to_string(N) + ")", N * 2, [&] {
            ResultCache cache(N);
            for (int i = 0; i < N; ++i) {
                cache.put(static_cast<TaskId>(i + 1), std::any(i));
            }
            for (int i = 0; i < N; ++i) {
                cache.get(static_cast<TaskId>(i + 1));
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 6: Scheduler with linear DAG
    {
        constexpr int N = 200;
        auto r = benchmark("Scheduler linear DAG (" + std::to_string(N) + ")", N, [&] {
            Scheduler sched(4);
            std::vector<TaskId> ids;
            for (int i = 0; i < N; ++i) {
                ids.push_back(sched.add_task("t" + std::to_string(i),
                    [] { return std::any{}; }));
            }
            for (int i = 1; i < N; ++i) {
                sched.add_dependency(ids[i], ids[i - 1]);
            }
            sched.execute();
        });
        print_result(r); ++bench_count;
    }

    // Bench 7: Scheduler wide DAG
    {
        constexpr int N = 500;
        auto r = benchmark("Scheduler wide DAG (" + std::to_string(N) + ")", N, [&] {
            Scheduler sched(4);
            for (int i = 0; i < N; ++i) {
                sched.add_task("t" + std::to_string(i),
                    [] { return std::any{}; });
            }
            sched.execute();
        });
        print_result(r); ++bench_count;
    }

    // Bench 8: TokenBucketLimiter throughput
    {
        constexpr int N = 50000;
        auto r = benchmark("TokenBucket try_acquire (" + std::to_string(N) + ")", N, [&] {
            TokenBucketLimiter limiter(static_cast<double>(N), static_cast<double>(N));
            for (int i = 0; i < N; ++i) {
                limiter.try_acquire();
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 9: CircuitBreaker overhead (closed state)
    {
        constexpr int N = 50000;
        auto r = benchmark("CircuitBreaker exec (closed, " + std::to_string(N) + ")", N, [&] {
            CircuitBreaker cb("bench");
            for (int i = 0; i < N; ++i) {
                cb.execute([&]() { return i; });
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 10: Histogram record
    {
        constexpr int N = 100000;
        auto r = benchmark("Histogram record (" + std::to_string(N) + ")", N, [&] {
            Histogram hist(0, 1000, 100);
            for (int i = 0; i < N; ++i) {
                hist.record(static_cast<double>(i % 1000));
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 11: BoundedQueue throughput (single-threaded)
    {
        constexpr int N = 50000;
        auto r = benchmark("BoundedQueue push+pop (" + std::to_string(N) + ")", N * 2, [&] {
            BoundedQueue<int> q(N);
            for (int i = 0; i < N; ++i) {
                q.push(i);
            }
            for (int i = 0; i < N; ++i) {
                int v;
                q.try_pop(v);
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 12: CronScheduler overhead (schedule+remove)
    {
        constexpr int N = 1000;
        auto r = benchmark("CronScheduler schedule+remove (" + std::to_string(N) + ")", N * 2, [&] {
            CronScheduler cron;
            std::vector<uint64_t> ids;
            for (int i = 0; i < N; ++i) {
                ids.push_back(cron.schedule("j" + std::to_string(i),
                    std::chrono::seconds(60), []{} ));
            }
            for (auto id : ids) {
                cron.remove(id);
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 13: SpinLock contention
    {
        constexpr int N = 100000;
        auto r = benchmark("SpinLock contended (" + std::to_string(N) + ")", N, [&] {
            SpinLock sl;
            int counter = 0;
            ThreadPool pool(4);
            for (int i = 0; i < N; ++i) {
                pool.submit_void([&]() {
                    sl.lock();
                    ++counter;
                    sl.unlock();
                });
            }
            pool.wait_all();
        });
        print_result(r); ++bench_count;
    }

    // Bench 14: MetricsCollector increment
    {
        constexpr int N = 100000;
        auto r = benchmark("MetricsCollector increment (" + std::to_string(N) + ")", N, [&] {
            auto& mc = MetricsCollector::instance();
            mc.reset();
            for (int i = 0; i < N; ++i) {
                mc.increment("bench.counter");
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 15: AffinityPolicy selection
    {
        constexpr int N = 50000;
        auto r = benchmark("AffinityPolicy RoundRobin (" + std::to_string(N) + ")", N, [&] {
            AffinityPolicy policy(AffinityStrategy::RoundRobin, 8);
            for (int i = 0; i < N; ++i) {
                policy.select_worker(static_cast<TaskId>(i + 1), 8);
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 16: Timeline record
    {
        constexpr int N = 50000;
        auto r = benchmark("Timeline record (" + std::to_string(N) + ")", N, [&] {
            Timeline tl;
            for (int i = 0; i < N; ++i) {
                tl.record(static_cast<TaskId>(i + 1), EventType::Enqueue);
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 17: HealthChecker evaluate
    {
        constexpr int N = 10000;
        auto r = benchmark("HealthChecker evaluate (" + std::to_string(N) + ")", N, [&] {
            HealthChecker checker;
            HealthChecker::SystemMetrics metrics{50, 100, 5, 30.0, 50.0, 2, 4};
            for (int i = 0; i < N; ++i) {
                auto results = checker.evaluate(metrics);
                (void)results;
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 18: HookRegistry fire
    {
        constexpr int N = 50000;
        auto r = benchmark("HookRegistry fire (" + std::to_string(N) + ")", N, [&] {
            HookRegistry registry;
            int counter = 0;
            registry.on(HookEvent::AfterExecute, [&](const HookContext&) { ++counter; });
            HookContext ctx;
            for (int i = 0; i < N; ++i) {
                registry.fire(HookEvent::AfterExecute, ctx);
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 19: Graph SCC
    {
        constexpr int N = 200;
        TaskGraph g;
        for (int i = 1; i <= N; ++i) g.add_node_with_id(i, "");
        for (int i = 1; i < N; ++i) g.add_edge(i, i + 1);

        auto r = benchmark("Graph SCC (" + std::to_string(N) + " nodes)", 50, [&] {
            for (int i = 0; i < 50; ++i) {
                auto sccs = g.strongly_connected_components();
                (void)sccs;
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 20: CountdownLatch
    {
        auto r = benchmark("CountdownLatch (1000 countdowns)", 1000, [&] {
            CountdownLatch latch(1000);
            ThreadPool pool(4);
            for (int i = 0; i < 1000; ++i) {
                pool.submit_void([&latch]() { latch.count_down(); });
            }
            latch.wait();
        });
        print_result(r); ++bench_count;
    }

    // Bench 21: DrainController lifecycle
    {
        constexpr int N = 10000;
        auto r = benchmark("DrainController lifecycle (" + std::to_string(N) + ")", N * 2, [&] {
            DrainController dc;
            for (int i = 0; i < N; ++i) {
                dc.task_started();
                dc.task_finished();
            }
        });
        print_result(r); ++bench_count;
    }

    // Bench 22: Bulkhead acquire/release
    {
        constexpr int N = 50000;
        auto r = benchmark("Bulkhead acquire+release (" + std::to_string(N) + ")", N * 2, [&] {
            Bulkhead bh;
            bh.create_partition("work", 100);
            for (int i = 0; i < N; ++i) {
                bh.acquire("work");
                bh.release("work");
            }
        });
        print_result(r); ++bench_count;
    }

    std::cout << "\n========================================\n";
    std::cout << " " << bench_count << " benchmarks complete\n";
    std::cout << "========================================\n";

    return 0;
}
