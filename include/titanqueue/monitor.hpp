#pragma once
#include "common.hpp"
#include "graph.hpp"
#include <unordered_map>
#include <vector>
#include <mutex>
#include <string>
#include <chrono>
#include <algorithm>

namespace titanqueue {

struct TaskTiming {
    TaskId id;
    std::string name;
    TimePoint enqueued;
    TimePoint started;
    TimePoint finished;
    TaskState final_state = TaskState::Pending;

    Duration wait_duration() const {
        if (started == TimePoint{}) return Duration::zero();
        return started - enqueued;
    }

    Duration exec_duration() const {
        if (finished == TimePoint{} || started == TimePoint{}) return Duration::zero();
        return finished - started;
    }

    Duration total_duration() const {
        if (finished == TimePoint{}) return Duration::zero();
        return finished - enqueued;
    }
};

struct GanttEntry {
    TaskId id;
    std::string name;
    double start_offset_ms;
    double duration_ms;
    TaskState state;
};

class ExecutionMonitor {
public:
    ExecutionMonitor() = default;

    void record_enqueue(TaskId id, const std::string& name);
    void record_start(TaskId id);
    void record_finish(TaskId id, TaskState state);

    const TaskTiming& timing(TaskId id) const;
    std::vector<TaskTiming> all_timings() const;

    std::vector<TaskId> critical_path(const TaskGraph& graph) const;
    double critical_path_duration_ms(const TaskGraph& graph) const;

    std::vector<GanttEntry> gantt_data() const;

    struct Summary {
        size_t total_tasks = 0;
        size_t completed = 0;
        size_t failed = 0;
        size_t cancelled = 0;
        double total_execution_ms = 0;
        double total_wait_ms = 0;
        double avg_execution_ms = 0;
        double avg_wait_ms = 0;
        double max_execution_ms = 0;
        double min_execution_ms = 0;
        double makespan_ms = 0;
        double parallelism_factor = 0;
        TaskId slowest_task = INVALID_TASK_ID;
        TaskId fastest_task = INVALID_TASK_ID;
    };

    Summary summary() const;

    double utilization(size_t num_threads) const;

    std::vector<TaskId> bottlenecks(size_t top_n = 5) const;

    void clear();
    size_t task_count() const;

private:
    mutable std::mutex mtx_;
    std::unordered_map<TaskId, TaskTiming> timings_;
    TimePoint first_enqueue_;
    bool first_set_ = false;
};

} // namespace titanqueue
