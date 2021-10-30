#pragma once
#include "common.hpp"
#include "graph.hpp"
#include "thread_pool.hpp"
#include "task.hpp"
#include "watchdog.hpp"
#include "hooks.hpp"
#include "metrics.hpp"
#include <unordered_map>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <vector>
#include <any>

namespace titanqueue {

enum class ExecutionPolicy {
    Parallel,
    Sequential
};

enum class FailurePolicy {
    FailFast,
    CancelDependents,
    ContinueAll
};

struct SchedulerConfig {
    size_t num_threads = 0;
    ExecutionPolicy execution_policy = ExecutionPolicy::Parallel;
    FailurePolicy failure_policy = FailurePolicy::CancelDependents;
    bool enable_stats = true;
};

struct TaskExecInfo {
    TaskId id;
    TaskState state;
    std::string name;
    Duration execution_time;
    Duration wait_time;
    int retry_count;
    std::string error_message;
};

class Scheduler {
public:
    explicit Scheduler(const SchedulerConfig& config = {});
    explicit Scheduler(size_t num_threads);
    ~Scheduler();

    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    TaskId add_task(const std::string& name, TaskFunction work,
                    TaskPriority priority = TaskPriority::Normal);
    TaskId add_task(TaskDescriptor desc);

    void add_dependency(TaskId dependent, TaskId dependency);
    void add_dependencies(TaskId dependent, const std::vector<TaskId>& dependencies);

    void execute();
    void execute_async(std::function<void(bool)> on_complete = nullptr);

    TaskState task_state(TaskId id) const;
    std::any task_result(TaskId id) const;
    std::string task_error(TaskId id) const;
    TaskExecInfo task_info(TaskId id) const;

    std::vector<TaskExecInfo> all_task_info() const;
    size_t task_count() const;
    size_t completed_count() const;
    size_t failed_count() const;

    const TaskGraph& graph() const;

    void reset();
    void cancel_all();

    /// Access the hook registry for this scheduler.
    HookRegistry& hooks();
    const HookRegistry& hooks() const;

    /// Enable metrics collection during execution.
    /// Records tasks.completed, tasks.failed, task.duration histogram.
    void enable_metrics(bool enabled = true);
    bool metrics_enabled() const;

    bool has_failures() const;
    std::vector<TaskId> failed_tasks() const;
    std::vector<TaskId> completed_tasks() const;

private:
    void execute_internal();
    void dispatch_ready_tasks();
    void dispatch_successors(TaskId completed_id);
    void dispatch_task_locked(TaskId id);
    void on_task_complete(TaskId id);
    void on_task_failed(TaskId id);
    void cancel_descendants(TaskId id);
    bool all_predecessors_done(TaskId id) const;
    bool all_predecessors_done_locked(TaskId id) const;
    void on_task_complete_internal(TaskId id);

    SchedulerConfig config_;
    TaskGraph graph_;
    IdGenerator id_gen_;
    std::unordered_map<TaskId, TaskDescriptor> tasks_;

    mutable std::mutex mtx_;
    std::condition_variable done_cv_;
    std::unique_ptr<ThreadPool> pool_;

    std::atomic<size_t> completed_{0};
    std::atomic<size_t> finished_count_{0};  // completed + failed + cancelled
    std::atomic<size_t> dispatched_{0};
    std::atomic<bool> failed_{false};
    std::atomic<bool> executing_{false};
    std::thread async_thread_;  // joinable thread for execute_async
    std::unique_ptr<TimeoutWatchdog> watchdog_;
    HookRegistry hooks_;
    bool metrics_enabled_ = false;
};

} // namespace titanqueue
