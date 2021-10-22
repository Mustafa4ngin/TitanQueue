#include "test_helpers.hpp"
#include <titanqueue/cron.hpp>
#include <atomic>
#include <chrono>
#include <thread>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Cron, ScheduleAndRun) {
    CronScheduler cron;
    std::atomic<int> count{0};

    cron.schedule("tick", milliseconds(30), [&] { count++; });
    cron.start();

    std::this_thread::sleep_for(milliseconds(100));
    cron.stop();

    TITAN_ASSERT_GE(count.load(), 2);
}

TITAN_TEST(Cron, ScheduleDelayed) {
    CronScheduler cron;
    std::atomic<int> count{0};

    cron.schedule_delayed("delayed", milliseconds(50), milliseconds(30), [&] { count++; });
    cron.start();

    std::this_thread::sleep_for(milliseconds(30));
    TITAN_ASSERT_EQ(count.load(), 0); // not yet

    std::this_thread::sleep_for(milliseconds(80));
    cron.stop();

    TITAN_ASSERT_GE(count.load(), 1);
}

TITAN_TEST(Cron, Remove) {
    CronScheduler cron;
    std::atomic<int> count{0};

    auto id = cron.schedule("tick", milliseconds(20), [&] { count++; });
    cron.start();

    std::this_thread::sleep_for(milliseconds(60));
    int before = count.load();
    cron.remove(id);

    std::this_thread::sleep_for(milliseconds(60));
    int after = count.load();

    cron.stop();

    // Count should not have increased much after removal
    TITAN_ASSERT_LE(after - before, 1);
}

TITAN_TEST(Cron, EnableDisable) {
    CronScheduler cron;
    std::atomic<int> count{0};

    auto id = cron.schedule("tick", milliseconds(20), [&] { count++; });
    cron.start();

    std::this_thread::sleep_for(milliseconds(50));
    cron.set_enabled(id, false);

    int before = count.load();
    std::this_thread::sleep_for(milliseconds(50));
    int after = count.load();

    cron.stop();
    TITAN_ASSERT_LE(after - before, 1);
}

TITAN_TEST(Cron, JobInfo) {
    CronScheduler cron;
    auto id = cron.schedule("my_job", milliseconds(50), [] {});
    auto info = cron.job_info(id);
    TITAN_ASSERT_EQ(info.name, std::string("my_job"));
    TITAN_ASSERT_EQ(info.id, id);
    TITAN_ASSERT_TRUE(info.enabled);
}

TITAN_TEST(Cron, JobCount) {
    CronScheduler cron;
    cron.schedule("a", milliseconds(100), [] {});
    cron.schedule("b", milliseconds(100), [] {});
    TITAN_ASSERT_EQ(cron.job_count(), 2u);

    auto jobs = cron.all_jobs();
    TITAN_ASSERT_EQ(jobs.size(), 2u);
}

TITAN_TEST(Cron, Trigger) {
    CronScheduler cron;
    std::atomic<int> count{0};

    auto id = cron.schedule("tick", seconds(60), [&] { count++; });
    // Don't start the scheduler, just trigger manually
    cron.trigger(id);
    TITAN_ASSERT_EQ(count.load(), 1);
}

TITAN_TEST(Cron, FailureTracking) {
    CronScheduler cron;
    std::atomic<int> count{0};

    cron.schedule("fail_job", milliseconds(20), [&] {
        count++;
        throw std::runtime_error("fail");
    });
    cron.start();

    std::this_thread::sleep_for(milliseconds(80));
    cron.stop();

    auto jobs = cron.all_jobs();
    TITAN_ASSERT_EQ(jobs.size(), 1u);
    TITAN_ASSERT_GT(jobs[0].failure_count, 0u);
    TITAN_ASSERT_GT(jobs[0].run_count, 0u);
}

TITAN_TEST(Cron, StartStop) {
    CronScheduler cron;
    TITAN_ASSERT_FALSE(cron.is_running());
    cron.start();
    TITAN_ASSERT_TRUE(cron.is_running());
    cron.stop();
    TITAN_ASSERT_FALSE(cron.is_running());
}

TITAN_TEST(Cron, MultipleJobs) {
    CronScheduler cron;
    std::atomic<int> a{0}, b{0};

    cron.schedule("a", milliseconds(25), [&] { a++; });
    cron.schedule("b", milliseconds(25), [&] { b++; });
    cron.start();

    std::this_thread::sleep_for(milliseconds(80));
    cron.stop();

    TITAN_ASSERT_GE(a.load(), 2);
    TITAN_ASSERT_GE(b.load(), 2);
}
