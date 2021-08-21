#include "test_helpers.hpp"
#include <titanqueue/monitor.hpp>
#include <thread>

using namespace titanqueue;

TITAN_TEST(Monitor, RecordEnqueue) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "task_a");
    auto t = mon.timing(1);
    TITAN_ASSERT_EQ(t.id, 1u);
    TITAN_ASSERT_EQ(t.name, std::string("task_a"));
}

TITAN_TEST(Monitor, RecordStartFinish) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "t");
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    mon.record_finish(1, TaskState::Completed);
    auto t = mon.timing(1);
    TITAN_ASSERT_EQ(static_cast<int>(t.final_state), static_cast<int>(TaskState::Completed));
    auto exec_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t.exec_duration()).count();
    TITAN_ASSERT_GE(exec_ms, 5);
}

TITAN_TEST(Monitor, WaitDuration) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "t");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    mon.record_start(1);
    auto t = mon.timing(1);
    auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t.wait_duration()).count();
    TITAN_ASSERT_GE(wait_ms, 5);
}

TITAN_TEST(Monitor, AllTimings) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_enqueue(2, "b");
    mon.record_enqueue(3, "c");
    auto all = mon.all_timings();
    TITAN_ASSERT_EQ(all.size(), 3u);
}

TITAN_TEST(Monitor, TimingNotFound) {
    ExecutionMonitor mon;
    TITAN_ASSERT_THROWS(mon.timing(999), TaskNotFoundError);
}

TITAN_TEST(Monitor, Summary) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    mon.record_finish(1, TaskState::Completed);

    mon.record_enqueue(2, "b");
    mon.record_start(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_finish(2, TaskState::Failed);

    auto s = mon.summary();
    TITAN_ASSERT_EQ(s.total_tasks, 2u);
    TITAN_ASSERT_EQ(s.completed, 1u);
    TITAN_ASSERT_EQ(s.failed, 1u);
    TITAN_ASSERT_GT(s.total_execution_ms, 0.0);
    TITAN_ASSERT_GT(s.makespan_ms, 0.0);
}

TITAN_TEST(Monitor, SlowestFastest) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "slow");
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    mon.record_finish(1, TaskState::Completed);

    mon.record_enqueue(2, "fast");
    mon.record_start(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    mon.record_finish(2, TaskState::Completed);

    auto s = mon.summary();
    TITAN_ASSERT_EQ(s.slowest_task, 1u);
    TITAN_ASSERT_EQ(s.fastest_task, 2u);
}

TITAN_TEST(Monitor, ParallelismFactor) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_enqueue(2, "b");
    mon.record_start(1);
    mon.record_start(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    mon.record_finish(1, TaskState::Completed);
    mon.record_finish(2, TaskState::Completed);

    auto s = mon.summary();
    TITAN_ASSERT_GT(s.parallelism_factor, 1.0);
}

TITAN_TEST(Monitor, Utilization) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    mon.record_finish(1, TaskState::Completed);

    double util = mon.utilization(2);
    TITAN_ASSERT_GT(util, 0.0);
    TITAN_ASSERT_LE(util, 1.0);
}

TITAN_TEST(Monitor, Bottlenecks) {
    ExecutionMonitor mon;
    for (int i = 1; i <= 5; ++i) {
        mon.record_enqueue(i, "t" + std::to_string(i));
        mon.record_start(i);
        std::this_thread::sleep_for(std::chrono::milliseconds(i * 2));
        mon.record_finish(i, TaskState::Completed);
    }
    auto bots = mon.bottlenecks(3);
    TITAN_ASSERT_EQ(bots.size(), 3u);
    TITAN_ASSERT_EQ(bots[0], 5u); // slowest first
}

TITAN_TEST(Monitor, GanttData) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_finish(1, TaskState::Completed);

    mon.record_enqueue(2, "b");
    mon.record_start(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_finish(2, TaskState::Completed);

    auto gantt = mon.gantt_data();
    TITAN_ASSERT_EQ(gantt.size(), 2u);
    TITAN_ASSERT_GE(gantt[0].start_offset_ms, 0.0);
    TITAN_ASSERT_GT(gantt[0].duration_ms, 0.0);
}

TITAN_TEST(Monitor, CriticalPath) {
    ExecutionMonitor mon;
    TaskGraph g;
    g.add_node_with_id(1, "a");
    g.add_node_with_id(2, "b");
    g.add_node_with_id(3, "c");
    g.add_edge(1, 2);
    g.add_edge(1, 3);

    mon.record_enqueue(1, "a");
    mon.record_start(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_finish(1, TaskState::Completed);

    mon.record_enqueue(2, "b");
    mon.record_start(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    mon.record_finish(2, TaskState::Completed);

    mon.record_enqueue(3, "c");
    mon.record_start(3);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    mon.record_finish(3, TaskState::Completed);

    auto cp = mon.critical_path(g);
    TITAN_ASSERT_GE(cp.size(), 2u);
    double cp_dur = mon.critical_path_duration_ms(g);
    TITAN_ASSERT_GT(cp_dur, 15.0);
}

TITAN_TEST(Monitor, Clear) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.clear();
    TITAN_ASSERT_THROWS(mon.timing(1), TaskNotFoundError);
}

TITAN_TEST(Monitor, EmptySummary) {
    ExecutionMonitor mon;
    auto s = mon.summary();
    TITAN_ASSERT_EQ(s.total_tasks, 0u);
    TITAN_ASSERT_NEAR(s.makespan_ms, 0.0, 0.001);
}

TITAN_TEST(Monitor, CancelledTasks) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_finish(1, TaskState::Cancelled);
    auto s = mon.summary();
    TITAN_ASSERT_EQ(s.cancelled, 1u);
}
