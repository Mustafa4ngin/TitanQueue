#include <titanqueue/thread_pool.hpp>
#include <titanqueue/graph.hpp>
#include <titanqueue/scheduler.hpp>
#include <titanqueue/priority_queue.hpp>
#include <titanqueue/cache.hpp>
#include <titanqueue/barrier.hpp>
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
    std::cout << std::left << std::setw(40) << r.name
              << std::right << std::setw(10) << std::fixed << std::setprecision(2)
              << r.total_ms << " ms"
              << std::setw(15) << static_cast<uint64_t>(r.ops_per_sec) << " ops/s"
              << "\n";
}

int main() {
    std::cout << "========================================\n";
    std::cout << " TitanQueue Benchmarks\n";
    std::cout << "========================================\n\n";

    // Bench 1: ThreadPool throughput
    {
        constexpr int N = 10000;
        auto r = benchmark("ThreadPool submit+wait (" + std::to_string(N) + " tasks)", N, [&] {
            ThreadPool pool(4);
            std::atomic<int> counter{0};
            for (int i = 0; i < N; ++i) {
                pool.submit_void([&counter]() { counter.fetch_add(1); });
            }
            pool.wait_all();
        });
        print_result(r);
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
        print_result(r);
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
        print_result(r);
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
        print_result(r);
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
        print_result(r);
    }

    // Bench 6: Scheduler with linear DAG
    {
        constexpr int N = 200;
        auto r = benchmark("Scheduler linear DAG (" + std::to_string(N) + " tasks)", N, [&] {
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
        print_result(r);
    }

    // Bench 7: Scheduler with wide DAG (max parallelism)
    {
        constexpr int N = 500;
        auto r = benchmark("Scheduler wide DAG (" + std::to_string(N) + " parallel tasks)", N, [&] {
            Scheduler sched(4);
            for (int i = 0; i < N; ++i) {
                sched.add_task("t" + std::to_string(i),
                    [] { return std::any{}; });
            }
            sched.execute();
        });
        print_result(r);
    }

    // Bench 8: SpinLock contention
    {
        constexpr int N = 100000;
        auto r = benchmark("SpinLock contended (" + std::to_string(N) + " locks)", N, [&] {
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
        print_result(r);
    }

    // Bench 9: CountdownLatch
    {
        auto r = benchmark("CountdownLatch (1000 countdowns)", 1000, [&] {
            CountdownLatch latch(1000);
            ThreadPool pool(4);
            for (int i = 0; i < 1000; ++i) {
                pool.submit_void([&latch]() { latch.count_down(); });
            }
            latch.wait();
        });
        print_result(r);
    }

    // Bench 10: Graph SCC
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
        print_result(r);
    }

    std::cout << "\n========================================\n";
    std::cout << " Benchmarks complete\n";
    std::cout << "========================================\n";

    return 0;
}
