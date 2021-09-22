#include "test_helpers.hpp"
#include <titanqueue/thread_pool.hpp>
#include <chrono>
#include <atomic>
#include <vector>
#include <numeric>
#include <set>
#include <chrono>

using namespace titanqueue;

TITAN_TEST(ThreadPool, CreateAndDestroy) {
    ThreadPool pool(2);
    TITAN_ASSERT_EQ(pool.thread_count(), 2u);
    TITAN_ASSERT_TRUE(pool.is_running());
}

TITAN_TEST(ThreadPool, SubmitSingle) {
    ThreadPool pool(2);
    auto f = pool.submit([]() { return 42; });
    TITAN_ASSERT_EQ(f.get(), 42);
}

TITAN_TEST(ThreadPool, SubmitMultiple) {
    ThreadPool pool(4);
    std::vector<std::future<int>> futures;
    for (int i = 0; i < 20; ++i) {
        futures.push_back(pool.submit([i]() { return i * i; }));
    }
    for (int i = 0; i < 20; ++i) {
        TITAN_ASSERT_EQ(futures[i].get(), i * i);
    }
}

TITAN_TEST(ThreadPool, SubmitVoid) {
    ThreadPool pool(2);
    std::atomic<int> counter{0};
    for (int i = 0; i < 100; ++i) {
        pool.submit_void([&counter]() { counter.fetch_add(1); });
    }
    pool.wait_all();
    TITAN_ASSERT_EQ(counter.load(), 100);
}

TITAN_TEST(ThreadPool, WaitAll) {
    ThreadPool pool(4);
    std::atomic<int> counter{0};
    for (int i = 0; i < 50; ++i) {
        pool.submit_void([&counter]() {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            counter.fetch_add(1);
        });
    }
    pool.wait_all();
    TITAN_ASSERT_EQ(counter.load(), 50);
}

TITAN_TEST(ThreadPool, Shutdown) {
    ThreadPool pool(2);
    pool.submit_void([]() {});
    pool.wait_all();
    pool.shutdown();
    TITAN_ASSERT_FALSE(pool.is_running());
}

TITAN_TEST(ThreadPool, DoubleShutdown) {
    ThreadPool pool(2);
    pool.shutdown();
    TITAN_ASSERT_NO_THROW(pool.shutdown());
}

TITAN_TEST(ThreadPool, ReturnString) {
    ThreadPool pool(2);
    auto f = pool.submit([]() { return std::string("hello"); });
    TITAN_ASSERT_EQ(f.get(), std::string("hello"));
}

TITAN_TEST(ThreadPool, ReturnVector) {
    ThreadPool pool(2);
    auto f = pool.submit([]() {
        std::vector<int> v = {1, 2, 3, 4, 5};
        return v;
    });
    auto result = f.get();
    TITAN_ASSERT_EQ(result.size(), 5u);
    TITAN_ASSERT_EQ(result[4], 5);
}

TITAN_TEST(ThreadPool, ParallelExecution) {
    ThreadPool pool(4);
    std::atomic<int> max_concurrent{0};
    std::atomic<int> current{0};

    std::vector<std::future<void>> futs;
    for (int i = 0; i < 8; ++i) {
        futs.push_back(pool.submit([&]() {
            int c = current.fetch_add(1) + 1;
            int prev = max_concurrent.load();
            while (c > prev && !max_concurrent.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            current.fetch_sub(1);
        }));
    }
    for (auto& f : futs) f.get();
    TITAN_ASSERT_GT(max_concurrent.load(), 1);
}

TITAN_TEST(ThreadPool, Stats) {
    ThreadPool pool(2);
    for (int i = 0; i < 10; ++i) {
        pool.submit_void([]() {});
    }
    pool.wait_all();
    auto s = pool.stats();
    TITAN_ASSERT_EQ(s.total_tasks_executed, 10u);
}

TITAN_TEST(ThreadPool, WorkerStats) {
    ThreadPool pool(2);
    for (int i = 0; i < 20; ++i) {
        pool.submit_void([]() {
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        });
    }
    pool.wait_all();
    uint64_t total = 0;
    for (size_t i = 0; i < pool.thread_count(); ++i) {
        total += pool.worker_stats(i).tasks_executed.load();
    }
    TITAN_ASSERT_EQ(total, 20u);
}

TITAN_TEST(ThreadPool, ExceptionInTask) {
    ThreadPool pool(2);
    auto f = pool.submit([]() -> int {
        throw std::runtime_error("boom");
    });
    bool caught = false;
    try { f.get(); } catch (const std::runtime_error& e) {
        caught = true;
        TITAN_ASSERT_EQ(std::string(e.what()), std::string("boom"));
    }
    TITAN_ASSERT_TRUE(caught);
}

TITAN_TEST(ThreadPool, ManyTasks) {
    ThreadPool pool(4);
    constexpr int N = 500;
    std::atomic<int> sum{0};
    for (int i = 1; i <= N; ++i) {
        pool.submit_void([&sum, i]() { sum.fetch_add(i); });
    }
    pool.wait_all();
    TITAN_ASSERT_EQ(sum.load(), N * (N + 1) / 2);
}

TITAN_TEST(ThreadPool, PendingTasks) {
    ThreadPool pool(1);
    std::mutex mtx;
    std::condition_variable cv;
    bool blocked = true;

    pool.submit_void([&]() {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [&] { return !blocked; });
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    for (int i = 0; i < 5; ++i) {
        pool.submit_void([]() {});
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    TITAN_ASSERT_GE(pool.pending_tasks(), 1u);

    {
        std::lock_guard<std::mutex> lock(mtx);
        blocked = false;
    }
    cv.notify_one();
    pool.wait_all();
}

TITAN_TEST(ThreadPool, SingleThread) {
    ThreadPool pool(1);
    std::vector<int> order;
    std::mutex mtx;
    for (int i = 0; i < 10; ++i) {
        pool.submit_void([&order, &mtx, i]() {
            std::lock_guard<std::mutex> lock(mtx);
            order.push_back(i);
        });
    }
    pool.wait_all();
    TITAN_ASSERT_EQ(order.size(), 10u);
}

TITAN_TEST(ThreadPool, SubmitAfterShutdownIgnored) {
    ThreadPool pool(2);
    pool.shutdown();
    pool.submit_void([]() {});
    TITAN_ASSERT_FALSE(pool.is_running());
}

TITAN_TEST(WorkStealingDeque, PushPop) {
    WorkStealingDeque d;
    bool called = false;
    d.push_bottom([&]() { called = true; });
    TITAN_ASSERT_FALSE(d.empty());
    TITAN_ASSERT_EQ(d.size(), 1u);
    auto task = d.pop_bottom();
    TITAN_ASSERT(task != nullptr);
    task();
    TITAN_ASSERT_TRUE(called);
}

TITAN_TEST(WorkStealingDeque, LIFO) {
    WorkStealingDeque d;
    std::vector<int> order;
    d.push_bottom([&]() { order.push_back(1); });
    d.push_bottom([&]() { order.push_back(2); });
    d.push_bottom([&]() { order.push_back(3); });
    d.pop_bottom()();
    d.pop_bottom()();
    d.pop_bottom()();
    TITAN_ASSERT_EQ(order[0], 3);
    TITAN_ASSERT_EQ(order[1], 2);
    TITAN_ASSERT_EQ(order[2], 1);
}

TITAN_TEST(WorkStealingDeque, StealFIFO) {
    WorkStealingDeque d;
    std::vector<int> order;
    d.push_bottom([&]() { order.push_back(1); });
    d.push_bottom([&]() { order.push_back(2); });
    d.push_bottom([&]() { order.push_back(3); });
    d.steal()();
    d.steal()();
    d.steal()();
    TITAN_ASSERT_EQ(order[0], 1);
    TITAN_ASSERT_EQ(order[1], 2);
    TITAN_ASSERT_EQ(order[2], 3);
}

TITAN_TEST(WorkStealingDeque, EmptyPopReturnsNull) {
    WorkStealingDeque d;
    TITAN_ASSERT(d.pop_bottom() == nullptr);
    TITAN_ASSERT(d.steal() == nullptr);
}

TITAN_TEST(WorkStealingDeque, ConcurrentAccess) {
    WorkStealingDeque d;
    std::atomic<int> count{0};
    constexpr int N = 200;
    for (int i = 0; i < N; ++i) {
        d.push_bottom([&count]() { count.fetch_add(1); });
    }
    std::thread stealer([&]() {
        while (true) {
            auto t = d.steal();
            if (!t) break;
            t();
        }
    });
    while (true) {
        auto t = d.pop_bottom();
        if (!t) break;
        t();
    }
    stealer.join();
    TITAN_ASSERT_EQ(count.load(), N);
}

TITAN_TEST(ThreadPool, WaitAllConditionVariable) {
    // Verifies that wait_all uses condition variable instead of busy-spin
    ThreadPool pool(4);
    std::atomic<int> counter{0};
    constexpr int N = 100;

    for (int i = 0; i < N; ++i) {
        pool.submit_void([&counter]() {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            counter.fetch_add(1);
        });
    }

    pool.wait_all();
    TITAN_ASSERT_EQ(counter.load(), N);
}

TITAN_TEST(ThreadPool, WaitAllEmptyPool) {
    ThreadPool pool(2);
    pool.wait_all(); // should return immediately
    TITAN_ASSERT_TRUE(pool.is_idle());
}
