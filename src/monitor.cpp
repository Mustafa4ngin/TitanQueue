#include <titanqueue/monitor.hpp>
#include <limits>
#include <numeric>
#include <cmath>

namespace titanqueue {

void ExecutionMonitor::record_enqueue(TaskId id, const std::string& name) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto now = Clock::now();
    timings_[id] = {id, name, now, {}, {}, TaskState::Pending};
    if (!first_set_) {
        first_enqueue_ = now;
        first_set_ = true;
    }
}

void ExecutionMonitor::record_start(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = timings_.find(id);
    if (it != timings_.end()) {
        it->second.started = Clock::now();
        it->second.final_state = TaskState::Running;
    }
}

void ExecutionMonitor::record_finish(TaskId id, TaskState state) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = timings_.find(id);
    if (it != timings_.end()) {
        it->second.finished = Clock::now();
        it->second.final_state = state;
    }
}

const TaskTiming& ExecutionMonitor::timing(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = timings_.find(id);
    if (it == timings_.end()) throw TaskNotFoundError(id);
    return it->second;
}

std::vector<TaskTiming> ExecutionMonitor::all_timings() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TaskTiming> result;
    result.reserve(timings_.size());
    for (auto& [id, t] : timings_) result.push_back(t);
    std::sort(result.begin(), result.end(),
              [](const TaskTiming& a, const TaskTiming& b) {
                  return a.enqueued < b.enqueued;
              });
    return result;
}

std::vector<TaskId> ExecutionMonitor::critical_path(
    const TaskGraph& graph) const {
    std::lock_guard<std::mutex> lock(mtx_);

    std::unordered_map<TaskId, double> weights;
    for (auto& [id, t] : timings_) {
        auto ms = std::chrono::duration<double, std::milli>(t.exec_duration()).count();
        weights[id] = ms;
    }

    return graph.critical_path(weights);
}

double ExecutionMonitor::critical_path_duration_ms(
    const TaskGraph& graph) const {
    auto path = critical_path(graph);
    double total = 0;
    std::lock_guard<std::mutex> lock(mtx_);
    for (TaskId id : path) {
        auto it = timings_.find(id);
        if (it != timings_.end()) {
            total += std::chrono::duration<double, std::milli>(
                it->second.exec_duration()).count();
        }
    }
    return total;
}

std::vector<GanttEntry> ExecutionMonitor::gantt_data() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<GanttEntry> result;

    for (auto& [id, t] : timings_) {
        if (t.started == TimePoint{}) continue;
        double offset = std::chrono::duration<double, std::milli>(
            t.started - first_enqueue_).count();
        double dur = std::chrono::duration<double, std::milli>(
            t.exec_duration()).count();
        result.push_back({id, t.name, offset, dur, t.final_state});
    }

    std::sort(result.begin(), result.end(),
              [](const GanttEntry& a, const GanttEntry& b) {
                  return a.start_offset_ms < b.start_offset_ms;
              });
    return result;
}

ExecutionMonitor::Summary ExecutionMonitor::summary() const {
    std::lock_guard<std::mutex> lock(mtx_);
    Summary s;
    s.total_tasks = timings_.size();

    double max_exec = 0;
    double min_exec = std::numeric_limits<double>::max();
    TimePoint latest_finish;
    TaskId slowest = INVALID_TASK_ID, fastest = INVALID_TASK_ID;

    for (auto& [id, t] : timings_) {
        switch (t.final_state) {
            case TaskState::Completed: ++s.completed; break;
            case TaskState::Failed: ++s.failed; break;
            case TaskState::Cancelled: ++s.cancelled; break;
            default: break;
        }

        double exec_ms = std::chrono::duration<double, std::milli>(
            t.exec_duration()).count();
        double wait_ms = std::chrono::duration<double, std::milli>(
            t.wait_duration()).count();

        s.total_execution_ms += exec_ms;
        s.total_wait_ms += wait_ms;

        if (exec_ms > max_exec) {
            max_exec = exec_ms;
            slowest = id;
        }
        if (exec_ms < min_exec && exec_ms > 0) {
            min_exec = exec_ms;
            fastest = id;
        }

        if (t.finished > latest_finish) latest_finish = t.finished;
    }

    s.max_execution_ms = max_exec;
    s.min_execution_ms = (min_exec == std::numeric_limits<double>::max()) ? 0 : min_exec;
    s.slowest_task = slowest;
    s.fastest_task = fastest;

    if (s.completed > 0) {
        s.avg_execution_ms = s.total_execution_ms / s.completed;
        s.avg_wait_ms = s.total_wait_ms / s.completed;
    }

    if (first_set_ && latest_finish > first_enqueue_) {
        s.makespan_ms = std::chrono::duration<double, std::milli>(
            latest_finish - first_enqueue_).count();
    }

    if (s.makespan_ms > 0) {
        s.parallelism_factor = s.total_execution_ms / s.makespan_ms;
    }

    return s;
}

double ExecutionMonitor::utilization(size_t num_threads) const {
    auto s = summary();
    if (s.makespan_ms <= 0 || num_threads == 0) return 0;
    return s.total_execution_ms / (s.makespan_ms * num_threads);
}

std::vector<TaskId> ExecutionMonitor::bottlenecks(size_t top_n) const {
    std::lock_guard<std::mutex> lock(mtx_);

    std::vector<std::pair<TaskId, double>> tasks;
    for (auto& [id, t] : timings_) {
        double ms = std::chrono::duration<double, std::milli>(
            t.exec_duration()).count();
        tasks.push_back({id, ms});
    }

    std::sort(tasks.begin(), tasks.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });

    std::vector<TaskId> result;
    for (size_t i = 0; i < std::min(top_n, tasks.size()); ++i) {
        result.push_back(tasks[i].first);
    }
    return result;
}

void ExecutionMonitor::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    timings_.clear();
    first_set_ = false;
}

size_t ExecutionMonitor::task_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return timings_.size();
}

} // namespace titanqueue
