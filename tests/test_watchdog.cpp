#include "test_helpers.hpp"
#include <titanqueue/watchdog.hpp>
#include <titanqueue/scheduler.hpp>
#include <atomic>
#include <thread>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Watchdog, BasicTimeout) {
    TimeoutWatchdog wd(milliseconds(10));
    wd.start();

    std::atomic<bool> timed_out{false};
    std::atomic<TaskId> timed_out_id{0};

    auto deadline = Clock::now() + milliseconds(50);
    wd.watch(1, deadline, [&](TaskId id) {
        timed_out = true;
        timed_out_id = id;
    });

    std::this_thread::sleep_for(milliseconds(100));
    TITAN_ASSERT_TRUE(timed_out.load());
    TITAN_ASSERT_EQ(timed_out_id.load(), 1u);

    wd.stop();
}

TITAN_TEST(Watchdog, NoTimeoutIfUnwatched) {
    TimeoutWatchdog wd(milliseconds(10));
    wd.start();

    std::atomic<bool> timed_out{false};

    auto deadline = Clock::now() + milliseconds(200);
    wd.watch(1, deadline, [&](TaskId) { timed_out = true; });

    // Complete the task before deadline
    std::this_thread::sleep_for(milliseconds(20));
    wd.unwatch(1);

    std::this_thread::sleep_for(milliseconds(250));
    TITAN_ASSERT_FALSE(timed_out.load());

    wd.stop();
}

TITAN_TEST(Watchdog, MultipleTimeouts) {
    TimeoutWatchdog wd(milliseconds(10));
    wd.start();

    std::atomic<int> timeout_count{0};

    auto now = Clock::now();
    wd.watch(1, now + milliseconds(30), [&](TaskId) { timeout_count++; });
    wd.watch(2, now + milliseconds(30), [&](TaskId) { timeout_count++; });
    wd.watch(3, now + milliseconds(30), [&](TaskId) { timeout_count++; });

    std::this_thread::sleep_for(milliseconds(100));
    TITAN_ASSERT_EQ(timeout_count.load(), 3);

    wd.stop();
}

TITAN_TEST(Watchdog, Stats) {
    TimeoutWatchdog wd(milliseconds(10));
    wd.start();

    auto now = Clock::now();
    wd.watch(1, now + milliseconds(20), [](TaskId) {});
    wd.watch(2, now + milliseconds(500), [](TaskId) {});
    wd.unwatch(2);

    std::this_thread::sleep_for(milliseconds(60));

    auto s = wd.stats();
    TITAN_ASSERT_EQ(s.tasks_watched, 2u);
    TITAN_ASSERT_EQ(s.tasks_completed, 1u);
    TITAN_ASSERT_GE(s.timeouts_triggered, 1u);
    TITAN_ASSERT_GT(s.check_cycles, 0u);

    wd.stop();
}

TITAN_TEST(Watchdog, StartStop) {
    TimeoutWatchdog wd;
    TITAN_ASSERT_FALSE(wd.is_running());

    wd.start();
    TITAN_ASSERT_TRUE(wd.is_running());

    wd.stop();
    TITAN_ASSERT_FALSE(wd.is_running());
}

TITAN_TEST(Watchdog, WatchedCount) {
    TimeoutWatchdog wd(milliseconds(10));
    wd.start();

    auto far = Clock::now() + seconds(60);
    wd.watch(1, far, [](TaskId) {});
    wd.watch(2, far, [](TaskId) {});
    TITAN_ASSERT_EQ(wd.watched_count(), 2u);

    wd.unwatch(1);
    TITAN_ASSERT_EQ(wd.watched_count(), 1u);

    wd.stop();
}

TITAN_TEST(Watchdog, SchedulerTimeoutEnforcement) {
    // A task with a 50ms timeout that sleeps for 200ms should be marked Failed
    Scheduler sched(2);

    TaskDescriptor desc;
    desc.name = "slow_task";
    desc.work = []() -> std::any {
        std::this_thread::sleep_for(milliseconds(300));
        return std::any(42);
    };
    desc.timeout = milliseconds(50);

    auto t = sched.add_task(std::move(desc));
    sched.execute();

    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t)),
                    static_cast<int>(TaskState::Failed));
    auto err = sched.task_error(t);
    TITAN_ASSERT_TRUE(err.find("timed out") != std::string::npos ||
                      err.find("Timed out") != std::string::npos ||
                      err.find("timeout") != std::string::npos);
}

TITAN_TEST(Watchdog, SchedulerNoTimeoutFastTask) {
    // A task with a 500ms timeout that finishes in 10ms should succeed
    Scheduler sched(2);

    TaskDescriptor desc;
    desc.name = "fast_task";
    desc.work = []() -> std::any {
        std::this_thread::sleep_for(milliseconds(10));
        return std::any(99);
    };
    desc.timeout = milliseconds(500);

    auto t = sched.add_task(std::move(desc));
    sched.execute();

    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t)),
                    static_cast<int>(TaskState::Completed));
    TITAN_ASSERT_EQ(std::any_cast<int>(sched.task_result(t)), 99);
}

TITAN_TEST(Watchdog, SchedulerTimeoutCancelsDependents) {
    SchedulerConfig cfg;
    cfg.num_threads = 2;
    cfg.failure_policy = FailurePolicy::CancelDependents;
    Scheduler sched(cfg);

    TaskDescriptor slow;
    slow.name = "slow";
    slow.work = []() -> std::any {
        std::this_thread::sleep_for(milliseconds(300));
        return std::any{};
    };
    slow.timeout = milliseconds(50);

    auto t1 = sched.add_task(std::move(slow));
    auto t2 = sched.add_task("dependent", [] { return std::any(1); });
    sched.add_dependency(t2, t1);

    sched.execute();

    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t1)),
                    static_cast<int>(TaskState::Failed));
    TITAN_ASSERT_EQ(static_cast<int>(sched.task_state(t2)),
                    static_cast<int>(TaskState::Cancelled));
}
