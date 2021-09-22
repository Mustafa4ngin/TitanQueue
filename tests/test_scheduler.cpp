#include "test_helpers.hpp"
#include <titanqueue/scheduler.hpp>
#include <atomic>
#include <thread>
#include <set>

using namespace titanqueue;

TITAN_TEST(Scheduler, SingleTask) {
    Scheduler sched(2);
    auto t = sched.add_task("task1", [] { return std::any(42); });
    sched.execute();
    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t)), static_cast<int>(TaskState::Completed));
    TITAN_ASSERT_EQ(std::any_cast<int>(sched.task_result(t)), 42);
}

TITAN_TEST(Scheduler, LinearDependencies) {
    Scheduler sched(2);
    std::vector<int> order;
    std::mutex mtx;

    auto t1 = sched.add_task("t1", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(1);
        return std::any{};
    });
    auto t2 = sched.add_task("t2", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(2);
        return std::any{};
    });
    auto t3 = sched.add_task("t3", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(3);
        return std::any{};
    });

    sched.add_dependency(t2, t1);
    sched.add_dependency(t3, t2);
    sched.execute();

    TITAN_ASSERT_EQ(order.size(), 3u);
    TITAN_ASSERT_EQ(order[0], 1);
    TITAN_ASSERT_EQ(order[1], 2);
    TITAN_ASSERT_EQ(order[2], 3);
}

TITAN_TEST(Scheduler, DiamondDependencies) {
    Scheduler sched(4);
    std::atomic<int> a_done{0}, b_done{0}, c_done{0}, d_done{0};

    auto a = sched.add_task("A", [&] { a_done = 1; return std::any{}; });
    auto b = sched.add_task("B", [&]() -> std::any {
        b_done = 1;
        return std::any{};
    });
    auto c = sched.add_task("C", [&]() -> std::any {
        c_done = 1;
        return std::any{};
    });
    auto d = sched.add_task("D", [&]() -> std::any {
        d_done = 1;
        return std::any{};
    });

    sched.add_dependency(b, a);
    sched.add_dependency(c, a);
    sched.add_dependency(d, b);
    sched.add_dependency(d, c);

    sched.execute();
    TITAN_ASSERT_EQ(d_done.load(), 1);
    TITAN_ASSERT_EQ(sched.completed_count(), 4u);
}

TITAN_TEST(Scheduler, ParallelExecution) {
    Scheduler sched(4);
    std::atomic<int> max_concurrent{0};
    std::atomic<int> current{0};

    for (int i = 0; i < 8; ++i) {
        sched.add_task("t" + std::to_string(i), [&]() -> std::any {
            int c = current.fetch_add(1) + 1;
            int prev = max_concurrent.load();
            while (c > prev && !max_concurrent.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            current.fetch_sub(1);
            return std::any{};
        });
    }

    sched.execute();
    TITAN_ASSERT_GE(max_concurrent.load(), 1);
}

TITAN_TEST(Scheduler, TaskFailure) {
    Scheduler sched(2);
    auto t = sched.add_task("fail", [] () -> std::any {
        throw std::runtime_error("crash");
    });
    sched.execute();
    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t)), static_cast<int>(TaskState::Failed));
    TITAN_ASSERT_TRUE(sched.has_failures());
    auto failed = sched.failed_tasks();
    TITAN_ASSERT_EQ(failed.size(), 1u);
    TITAN_ASSERT_EQ(failed[0], t);
}

TITAN_TEST(Scheduler, FailureCancelsDependents) {
    SchedulerConfig cfg;
    cfg.num_threads = 2;
    cfg.failure_policy = FailurePolicy::CancelDependents;
    Scheduler sched(cfg);

    auto t1 = sched.add_task("fail", [] () -> std::any {
        throw std::runtime_error("crash");
    });
    auto t2 = sched.add_task("dependent", [] { return std::any(1); });
    sched.add_dependency(t2, t1);
    sched.execute();

    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t1)), static_cast<int>(TaskState::Failed));
    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t2)), static_cast<int>(TaskState::Cancelled));
}

TITAN_TEST(Scheduler, CycleThrows) {
    Scheduler sched(2);
    auto a = sched.add_task("a", [] { return std::any{}; });
    auto b = sched.add_task("b", [] { return std::any{}; });
    sched.add_dependency(b, a);
    sched.add_dependency(a, b);
    TITAN_ASSERT_THROWS(sched.execute(), CycleError);
}

TITAN_TEST(Scheduler, TaskInfo) {
    Scheduler sched(2);
    auto t = sched.add_task("info_task", [] {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return std::any(99);
    });
    sched.execute();
    auto info = sched.task_info(t);
    TITAN_ASSERT_EQ(info.name, std::string("info_task"));
    TITAN_ASSERT_EQ(static_cast<int>(info.state), static_cast<int>(TaskState::Completed));
}

TITAN_TEST(Scheduler, AllTaskInfo) {
    Scheduler sched(2);
    sched.add_task("a", [] { return std::any{}; });
    sched.add_task("b", [] { return std::any{}; });
    sched.add_task("c", [] { return std::any{}; });
    sched.execute();
    auto all = sched.all_task_info();
    TITAN_ASSERT_EQ(all.size(), 3u);
}

TITAN_TEST(Scheduler, Reset) {
    Scheduler sched(2);
    auto t = sched.add_task("t", [] { return std::any(1); });
    sched.execute();
    TITAN_ASSERT_EQ(sched.completed_count(), 1u);
    sched.reset();
    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t)), static_cast<int>(TaskState::Pending));
}

TITAN_TEST(Scheduler, SequentialExecution) {
    SchedulerConfig cfg;
    cfg.num_threads = 1;
    cfg.execution_policy = ExecutionPolicy::Sequential;
    Scheduler sched(cfg);

    std::vector<int> order;
    std::mutex mtx;

    auto a = sched.add_task("a", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(1);
        return std::any{};
    });
    auto b = sched.add_task("b", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(2);
        return std::any{};
    });
    sched.add_dependency(b, a);
    sched.execute();

    TITAN_ASSERT_EQ(order.size(), 2u);
    TITAN_ASSERT_EQ(order[0], 1);
    TITAN_ASSERT_EQ(order[1], 2);
}

TITAN_TEST(Scheduler, EmptyScheduler) {
    Scheduler sched(2);
    TITAN_ASSERT_NO_THROW(sched.execute());
    TITAN_ASSERT_EQ(sched.task_count(), 0u);
}

TITAN_TEST(Scheduler, TaskNotFound) {
    Scheduler sched(2);
    TITAN_ASSERT_THROWS(sched.task_state(999), TaskNotFoundError);
}

TITAN_TEST(Scheduler, MultipleDependencies) {
    Scheduler sched(4);
    std::atomic<int> sum{0};

    auto t1 = sched.add_task("t1", [&] { sum += 1; return std::any{}; });
    auto t2 = sched.add_task("t2", [&] { sum += 2; return std::any{}; });
    auto t3 = sched.add_task("t3", [&] { sum += 3; return std::any{}; });
    auto t4 = sched.add_task("t4", [&] { return std::any(sum.load()); });

    sched.add_dependencies(t4, {t1, t2, t3});
    sched.execute();

    TITAN_ASSERT_EQ(std::any_cast<int>(sched.task_result(t4)), 6);
}

TITAN_TEST(Scheduler, TaskError) {
    Scheduler sched(2);
    auto t = sched.add_task("err", [] () -> std::any {
        throw std::runtime_error("err msg");
    });
    sched.execute();
    auto err = sched.task_error(t);
    TITAN_ASSERT_EQ(err, std::string("err msg"));
}

TITAN_TEST(Scheduler, CancelAll) {
    Scheduler sched(2);
    sched.add_task("a", [] { return std::any{}; });
    sched.add_task("b", [] { return std::any{}; });
    sched.cancel_all();
    for (auto& info : sched.all_task_info()) {
        TITAN_ASSERT_EQ(static_cast<int>(info.state), static_cast<int>(TaskState::Cancelled));
    }
}

TITAN_TEST(Scheduler, GraphAccess) {
    Scheduler sched(2);
    auto a = sched.add_task("a", [] { return std::any{}; });
    auto b = sched.add_task("b", [] { return std::any{}; });
    sched.add_dependency(b, a);
    TITAN_ASSERT_TRUE(sched.graph().has_edge(a, b));
}

TITAN_TEST(Scheduler, FailedCount) {
    Scheduler sched(2);
    sched.add_task("ok", [] { return std::any{}; });
    sched.add_task("fail", [] () -> std::any { throw std::runtime_error("x"); });
    sched.execute();
    TITAN_ASSERT_GE(sched.failed_count(), 1u);
}

TITAN_TEST(Scheduler, ContinueAllPolicy) {
    SchedulerConfig cfg;
    cfg.num_threads = 2;
    cfg.failure_policy = FailurePolicy::ContinueAll;
    Scheduler sched(cfg);

    auto t1 = sched.add_task("fail", [] () -> std::any {
        throw std::runtime_error("crash");
    });
    auto t2 = sched.add_task("ok", [] { return std::any(42); });
    sched.execute();

    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t2)), static_cast<int>(TaskState::Completed));
}

TITAN_TEST(Scheduler, Priority) {
    Scheduler sched(1);
    std::vector<int> order;
    std::mutex mtx;

    sched.add_task("low", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(0);
        return std::any{};
    }, TaskPriority::Low);
    sched.add_task("high", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(2);
        return std::any{};
    }, TaskPriority::High);
    sched.add_task("normal", [&] {
        std::lock_guard<std::mutex> lock(mtx);
        order.push_back(1);
        return std::any{};
    }, TaskPriority::Normal);

    sched.execute();
    TITAN_ASSERT_EQ(order.size(), 3u);
}

TITAN_TEST(Scheduler, LargeDAG) {
    Scheduler sched(4);
    std::atomic<int> count{0};
    constexpr int N = 50;

    std::vector<TaskId> ids;
    for (int i = 0; i < N; ++i) {
        ids.push_back(sched.add_task("t" + std::to_string(i), [&] {
            count.fetch_add(1);
            return std::any{};
        }));
    }
    for (int i = 1; i < N; ++i) {
        sched.add_dependency(ids[i], ids[i - 1]);
    }
    sched.execute();
    TITAN_ASSERT_EQ(count.load(), N);
    TITAN_ASSERT_EQ(sched.completed_count(), static_cast<size_t>(N));
}

TITAN_TEST(Scheduler, WideDAG) {
    Scheduler sched(4);
    std::atomic<int> count{0};

    auto root = sched.add_task("root", [&] {
        count.fetch_add(1);
        return std::any{};
    });

    for (int i = 0; i < 20; ++i) {
        auto child = sched.add_task("child_" + std::to_string(i), [&] {
            count.fetch_add(1);
            return std::any{};
        });
        sched.add_dependency(child, root);
    }

    sched.execute();
    TITAN_ASSERT_EQ(count.load(), 21);
}

TITAN_TEST(Scheduler, ParallelExecutionNotSerialized) {
    // Verifies that task work functions run outside the scheduler mutex,
    // allowing genuine parallel execution in the thread pool.
    Scheduler sched(4);
    std::atomic<int> max_concurrent{0};
    std::atomic<int> current{0};
    constexpr int N = 8;

    for (int i = 0; i < N; ++i) {
        sched.add_task("p" + std::to_string(i), [&]() -> std::any {
            int c = current.fetch_add(1) + 1;
            int prev = max_concurrent.load();
            while (c > prev && !max_concurrent.compare_exchange_weak(prev, c)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            current.fetch_sub(1);
            return std::any{};
        });
    }

    sched.execute();
    // With 4 threads and 80ms sleep, if tasks run in parallel,
    // max_concurrent should be > 1 (likely 4).
    TITAN_ASSERT_GT(max_concurrent.load(), 1);
}

TITAN_TEST(Scheduler, TaskDescriptorBuild) {
    Scheduler sched(2);
    TaskDescriptor desc;
    desc.name = "custom";
    desc.priority = TaskPriority::Critical;
    desc.work = [] { return std::any(100); };
    auto t = sched.add_task(std::move(desc));
    sched.execute();
    TITAN_ASSERT_EQ(std::any_cast<int>(sched.task_result(t)), 100);
}
