#include "test_helpers.hpp"
#include <titanqueue/scheduler.hpp>
#include <titanqueue/thread_pool.hpp>
#include <titanqueue/backpressure.hpp>
#include <titanqueue/rate_limiter.hpp>
#include <titanqueue/circuit_breaker.hpp>
#include <titanqueue/histogram.hpp>
#include <titanqueue/cache.hpp>
#include <titanqueue/priority_queue.hpp>
#include <titanqueue/affinity.hpp>
#include <titanqueue/timeline.hpp>
#include <titanqueue/barrier.hpp>
#include <titanqueue/health.hpp>
#include <atomic>
#include <thread>
#include <vector>
#include <random>
#include <set>

using namespace titanqueue;

// ---- Part 1: Heavy concurrency stress tests ----

TITAN_TEST(Stress, LargeDAG500Tasks) {
    Scheduler sched(4);
    std::atomic<int> counter{0};
    constexpr int N = 500;

    std::vector<TaskId> ids;
    for (int i = 0; i < N; ++i) {
        ids.push_back(sched.add_task("t" + std::to_string(i), [&counter] {
            counter.fetch_add(1);
            return std::any{};
        }));
    }

    // Create a layered DAG: 10 layers of 50 tasks each
    for (int layer = 1; layer < 10; ++layer) {
        for (int w = 0; w < 50; ++w) {
            int child = layer * 50 + w;
            int parent = (layer - 1) * 50 + w;
            if (child < N && parent < N) {
                sched.add_dependency(ids[child], ids[parent]);
            }
        }
    }

    sched.execute();
    TITAN_ASSERT_EQ(counter.load(), N);
    TITAN_ASSERT_EQ(sched.completed_count(), static_cast<size_t>(N));
}

TITAN_TEST(Stress, BoundedQueueConcurrentProducersConsumers) {
    BoundedQueue<int> queue(100);
    constexpr int NUM_PRODUCERS = 20;
    constexpr int NUM_CONSUMERS = 20;
    constexpr int ITEMS_PER_PRODUCER = 50;
    constexpr int TOTAL = NUM_PRODUCERS * ITEMS_PER_PRODUCER;

    std::atomic<int> produced{0};
    std::atomic<int> consumed{0};

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;

    for (int i = 0; i < NUM_PRODUCERS; ++i) {
        producers.emplace_back([&, i] {
            for (int j = 0; j < ITEMS_PER_PRODUCER; ++j) {
                queue.push(i * ITEMS_PER_PRODUCER + j);
                produced.fetch_add(1);
            }
        });
    }

    for (int i = 0; i < NUM_CONSUMERS; ++i) {
        consumers.emplace_back([&] {
            while (consumed.load() < TOTAL) {
                int val;
                if (queue.try_pop(val)) {
                    consumed.fetch_add(1);
                } else {
                    std::this_thread::yield();
                }
            }
        });
    }

    for (auto& t : producers) t.join();
    // Wait a bit for consumers to finish
    for (int i = 0; i < 1000 && consumed.load() < TOTAL; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Signal consumers to stop by closing
    queue.close();
    for (auto& t : consumers) t.join();

    TITAN_ASSERT_EQ(produced.load(), TOTAL);
    TITAN_ASSERT_EQ(consumed.load(), TOTAL);
}

TITAN_TEST(Stress, RateLimiterUnderContention) {
    TokenBucketLimiter limiter(1000.0, 100000.0); // large capacity, fast refill
    std::atomic<int> acquired{0};
    std::atomic<int> rejected{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < 200; ++j) {
                if (limiter.try_acquire()) {
                    acquired.fetch_add(1);
                } else {
                    rejected.fetch_add(1);
                }
            }
        });
    }

    for (auto& t : threads) t.join();
    int total = acquired.load() + rejected.load();
    TITAN_ASSERT_EQ(total, 8 * 200);
    TITAN_ASSERT_GT(acquired.load(), 0); // at least some should succeed
}

TITAN_TEST(Stress, CircuitBreakerStateMachine) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 3;
    cfg.reset_timeout = std::chrono::milliseconds(50);
    cfg.success_threshold = 2;
    CircuitBreaker cb("stress_test", cfg);

    // Phase 1: Trigger failures to open the circuit
    for (int i = 0; i < 3; ++i) {
        try {
            cb.execute([]() -> int { throw std::runtime_error("fail"); });
        } catch (...) {}
    }
    TITAN_ASSERT_TRUE(cb.state() == CircuitState::Open);

    // Phase 2: Requests should be rejected while open
    bool rejected = false;
    try {
        cb.execute([]() { return 42; });
    } catch (const TitanError&) {
        rejected = true;
    }
    TITAN_ASSERT_TRUE(rejected);

    // Phase 3: Wait for reset timeout, should transition to half-open
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    // Next call should be allowed (half-open probe)
    int result = 0;
    try {
        result = cb.execute([]() { return 99; });
    } catch (...) {}
    TITAN_ASSERT_EQ(result, 99);

    // One more success to close
    try {
        result = cb.execute([]() { return 100; });
    } catch (...) {}
    TITAN_ASSERT_TRUE(cb.state() == CircuitState::Closed);
}

TITAN_TEST(Stress, ConcurrentHistogramRecording) {
    Histogram hist(0, 1000, 50);
    constexpr int THREADS = 8;
    constexpr int OPS = 1000;

    std::vector<std::thread> threads;
    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back([&, i] {
            std::mt19937 rng(i * 42 + 7);
            std::uniform_real_distribution<double> dist(0, 1000);
            for (int j = 0; j < OPS; ++j) {
                hist.record(dist(rng));
            }
        });
    }

    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(hist.total_count(), static_cast<uint64_t>(THREADS * OPS));
    TITAN_ASSERT_GT(hist.mean(), 0.0);
    TITAN_ASSERT_LT(hist.mean(), 1000.0);
}

TITAN_TEST(Stress, ThreadPoolSaturation) {
    ThreadPool pool(2); // Only 2 threads
    std::atomic<int> running{0};
    std::atomic<int> max_running{0};
    std::atomic<int> completed{0};
    constexpr int N = 200;

    for (int i = 0; i < N; ++i) {
        pool.submit_void([&] {
            int r = running.fetch_add(1) + 1;
            int prev = max_running.load();
            while (r > prev && !max_running.compare_exchange_weak(prev, r)) {}
            std::this_thread::sleep_for(std::chrono::microseconds(50));
            running.fetch_sub(1);
            completed.fetch_add(1);
        });
    }

    pool.wait_all();
    TITAN_ASSERT_EQ(completed.load(), N);
    TITAN_ASSERT_LE(max_running.load(), 2); // never more than pool size
}

TITAN_TEST(Stress, ConcurrentCacheAccess) {
    ResultCache cache(500);
    constexpr int THREADS = 8;
    constexpr int OPS = 200;

    std::vector<std::thread> threads;
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < OPS; ++i) {
                TaskId id = static_cast<TaskId>(t * OPS + i + 1);
                cache.put(id, std::any(static_cast<int>(id)));
                cache.get(id);
            }
        });
    }

    for (auto& t : threads) t.join();
    auto stats = cache.stats();
    TITAN_ASSERT_EQ(stats.puts, static_cast<uint64_t>(THREADS * OPS));
    TITAN_ASSERT_GT(stats.hits, 0u);
}

TITAN_TEST(Stress, ConcurrentTimelineRecording) {
    Timeline tl;
    constexpr int THREADS = 8;
    constexpr int OPS = 500;

    std::vector<std::thread> threads;
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < OPS; ++i) {
                tl.record(static_cast<TaskId>(t * OPS + i + 1),
                          EventType::Enqueue, "stress");
            }
        });
    }

    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(tl.size(), static_cast<size_t>(THREADS * OPS));
}

// ---- Part 2: More advanced stress scenarios ----

TITAN_TEST(Stress, PriorityQueueLargeScale) {
    IndexedPriorityQueue<int> pq;
    constexpr int N = 2000;

    // Push a large number of items
    for (int i = 0; i < N; ++i) {
        pq.push(static_cast<TaskId>(i + 1), N - i);
    }
    TITAN_ASSERT_EQ(pq.size(), static_cast<size_t>(N));

    // Pop all - should come out in priority order
    int popped = 0;
    int prev = -1;
    while (!pq.empty()) {
        auto [id, prio] = pq.pop();
        TITAN_ASSERT_GE(prio, prev); // min-heap order
        prev = prio;
        ++popped;
    }
    TITAN_ASSERT_EQ(popped, N);
}

TITAN_TEST(Stress, AffinityPolicyConcurrent) {
    AffinityPolicy policy(AffinityStrategy::Sticky, 8);
    constexpr int THREADS = 8;
    constexpr int OPS = 500;

    std::vector<std::thread> threads;
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < OPS; ++i) {
                TaskId id = static_cast<TaskId>(t * OPS + i + 1);
                size_t w = policy.select_worker(id, 8);
                policy.record_execution(id, w);
            }
        });
    }
    for (auto& t : threads) t.join();

    auto stats = policy.stats();
    TITAN_ASSERT_EQ(stats.total_assignments, static_cast<uint64_t>(THREADS * OPS));
}

TITAN_TEST(Stress, BoundedQueueDropOldestUnderPressure) {
    BoundedQueue<int> queue(50, BackpressureStrategy::DropOldest);
    constexpr int N = 500;

    // Push more than capacity, oldest should be dropped
    for (int i = 0; i < N; ++i) {
        queue.push(i);
    }

    TITAN_ASSERT_EQ(queue.size(), 50u);

    // The remaining items should be the newest ones
    int first_val;
    TITAN_ASSERT_TRUE(queue.try_pop(first_val));
    TITAN_ASSERT_GE(first_val, N - 50); // should be from the last 50
}

TITAN_TEST(Stress, SchedulerDiamondDAG) {
    // Create a diamond DAG pattern: source -> N middle -> sink
    Scheduler sched(4);
    std::atomic<int> counter{0};
    constexpr int FAN_WIDTH = 100;

    auto source = sched.add_task("source", [&counter] {
        counter.fetch_add(1);
        return std::any{};
    });

    std::vector<TaskId> middle;
    for (int i = 0; i < FAN_WIDTH; ++i) {
        auto mid = sched.add_task("mid_" + std::to_string(i), [&counter] {
            counter.fetch_add(1);
            return std::any{};
        });
        sched.add_dependency(mid, source);
        middle.push_back(mid);
    }

    auto sink = sched.add_task("sink", [&counter] {
        counter.fetch_add(1);
        return std::any{};
    });
    for (auto mid : middle) {
        sched.add_dependency(sink, mid);
    }

    sched.execute();
    TITAN_ASSERT_EQ(counter.load(), FAN_WIDTH + 2); // source + middle + sink
    TITAN_ASSERT_EQ(sched.completed_count(), static_cast<size_t>(FAN_WIDTH + 2));
}

TITAN_TEST(Stress, ConcurrentSpinLockHammer) {
    SpinLock sl;
    std::atomic<int> counter{0};
    constexpr int THREADS = 8;
    constexpr int OPS = 2000;

    std::vector<std::thread> threads;
    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < OPS; ++j) {
                sl.lock();
                counter.fetch_add(1);
                sl.unlock();
            }
        });
    }
    for (auto& t : threads) t.join();
    TITAN_ASSERT_EQ(counter.load(), THREADS * OPS);
}

TITAN_TEST(Stress, HealthCheckerConcurrent) {
    HealthChecker checker;
    constexpr int THREADS = 4;
    constexpr int OPS = 500;

    std::vector<std::thread> threads;
    std::atomic<int> healthy_count{0};
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < OPS; ++i) {
                HealthChecker::SystemMetrics m{};
                m.queue_depth = static_cast<size_t>(i % 200);
                m.tasks_completed = 100;
                m.tasks_failed = static_cast<uint64_t>(i % 5);
                m.latency_p95_ms = static_cast<double>(i % 50);
                m.latency_p99_ms = static_cast<double>(i % 80);
                m.active_threads = static_cast<size_t>(i % 4);
                m.total_threads = 4;
                auto results = checker.evaluate(m);
                auto status = HealthChecker::overall_status(results);
                if (status == HealthStatus::Healthy) {
                    healthy_count.fetch_add(1);
                }
            }
        });
    }
    for (auto& t : threads) t.join();
    // Just verify no crashes and some were healthy
    TITAN_ASSERT_GT(healthy_count.load(), 0);
}

TITAN_TEST(Stress, CacheEvictionUnderLoad) {
    ResultCache cache(100); // small cache
    constexpr int N = 1000;

    // Insert way more than capacity
    for (int i = 0; i < N; ++i) {
        cache.put(static_cast<TaskId>(i + 1), std::any(i));
    }

    // Cache should be at capacity
    TITAN_ASSERT_EQ(cache.size(), 100u);

    // Recent items should be present
    TITAN_ASSERT_TRUE(cache.has(static_cast<TaskId>(N)));
    // Old items should be evicted
    TITAN_ASSERT_FALSE(cache.has(static_cast<TaskId>(1)));

    auto stats = cache.stats();
    TITAN_ASSERT_EQ(stats.puts, static_cast<uint64_t>(N));
    TITAN_ASSERT_GT(stats.evictions, 0u);
}

TITAN_TEST(Stress, ThreadPoolWorkStealing) {
    ThreadPool pool(4);
    std::atomic<int> counter{0};
    constexpr int N = 5000;

    // Submit all tasks to create work stealing opportunities
    for (int i = 0; i < N; ++i) {
        pool.submit_void([&counter] {
            counter.fetch_add(1);
        });
    }

    pool.wait_all();
    TITAN_ASSERT_EQ(counter.load(), N);

    auto stats = pool.stats();
    TITAN_ASSERT_EQ(stats.total_tasks_executed, static_cast<uint64_t>(N));
}
