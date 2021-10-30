#include <titanqueue/scheduler.hpp>
#include <algorithm>
#include <cassert>

namespace titanqueue {

Scheduler::Scheduler(const SchedulerConfig& config)
    : config_(config) {}

Scheduler::Scheduler(size_t num_threads) {
    config_.num_threads = num_threads;
}

Scheduler::~Scheduler() {
    if (pool_) pool_->shutdown();
    if (async_thread_.joinable()) async_thread_.join();
}

TaskId Scheduler::add_task(const std::string& name, TaskFunction work,
                           TaskPriority priority) {
    TaskDescriptor desc;
    desc.id = id_gen_.next();
    desc.name = name;
    desc.work = std::move(work);
    desc.priority = priority;
    TaskId id = desc.id;

    std::lock_guard<std::mutex> lock(mtx_);
    graph_.add_node_with_id(id, name);
    tasks_[id] = std::move(desc);
    return id;
}

TaskId Scheduler::add_task(TaskDescriptor desc) {
    if (desc.id == INVALID_TASK_ID) desc.id = id_gen_.next();
    TaskId id = desc.id;
    std::lock_guard<std::mutex> lock(mtx_);
    graph_.add_node_with_id(id, desc.name);
    tasks_[id] = std::move(desc);
    return id;
}

void Scheduler::add_dependency(TaskId dependent, TaskId dependency) {
    std::lock_guard<std::mutex> lock(mtx_);
    graph_.add_edge(dependency, dependent);
}

void Scheduler::add_dependencies(TaskId dependent,
                                 const std::vector<TaskId>& dependencies) {
    std::lock_guard<std::mutex> lock(mtx_);
    for (TaskId dep : dependencies) {
        graph_.add_edge(dep, dependent);
    }
}

void Scheduler::execute() {
    executing_ = true;
    completed_ = 0;
    finished_count_ = 0;
    dispatched_ = 0;
    failed_ = false;

    if (graph_.has_cycle()) {
        throw CycleError("Cannot execute: graph contains cycles");
    }

    size_t threads = config_.num_threads;
    if (threads == 0) threads = std::min(static_cast<size_t>(4),
                                         static_cast<size_t>(tasks_.size()));
    if (threads == 0) threads = 1;

    if (config_.execution_policy == ExecutionPolicy::Sequential) threads = 1;

    pool_ = std::make_unique<ThreadPool>(threads);

    // Start watchdog if any task has a timeout configured
    bool need_watchdog = false;
    for (auto& [id, task] : tasks_) {
        task.state = TaskState::Pending;
        task.retry_count = 0;
        task.error_message.clear();
        task.result = std::any{};
        if (task.has_timeout()) need_watchdog = true;
    }

    if (need_watchdog) {
        watchdog_ = std::make_unique<TimeoutWatchdog>();
        watchdog_->start();
    }

    dispatch_ready_tasks();

    {
        std::unique_lock<std::mutex> lock(mtx_);
        done_cv_.wait(lock, [this] {
            return finished_count_.load() >= tasks_.size();
        });
    }

    if (watchdog_) {
        watchdog_->stop();
        watchdog_.reset();
    }
    pool_->shutdown();
    pool_.reset();
    executing_ = false;
}

void Scheduler::execute_async(std::function<void(bool)> on_complete) {
    // Use a joinable thread stored as member to avoid dangling this pointer
    // when scheduler is destroyed while async execution is in progress.
    // For simplicity, we join any prior async thread and launch a new one.
    if (async_thread_.joinable()) async_thread_.join();
    async_thread_ = std::thread([this, on_complete = std::move(on_complete)]() {
        bool success = true;
        try {
            execute();
        } catch (...) {
            success = false;
        }
        if (on_complete) on_complete(success && !has_failures());
    });
}

TaskState Scheduler::task_state(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(id);
    if (it == tasks_.end()) throw TaskNotFoundError(id);
    return it->second.state;
}

std::any Scheduler::task_result(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(id);
    if (it == tasks_.end()) throw TaskNotFoundError(id);
    return it->second.result;
}

std::string Scheduler::task_error(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(id);
    if (it == tasks_.end()) throw TaskNotFoundError(id);
    return it->second.error_message;
}

TaskExecInfo Scheduler::task_info(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(id);
    if (it == tasks_.end()) throw TaskNotFoundError(id);
    return {it->second.id, it->second.state, it->second.name,
            it->second.execution_time(), it->second.wait_time(),
            it->second.retry_count, it->second.error_message};
}

std::vector<TaskExecInfo> Scheduler::all_task_info() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TaskExecInfo> infos;
    for (auto& [id, task] : tasks_) {
        infos.push_back({task.id, task.state, task.name,
                        task.execution_time(), task.wait_time(),
                        task.retry_count, task.error_message});
    }
    return infos;
}

size_t Scheduler::task_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return tasks_.size();
}

size_t Scheduler::completed_count() const {
    return completed_.load();
}

size_t Scheduler::failed_count() const {
    // Count from finished_count minus completed to avoid full scan
    size_t fin = finished_count_.load();
    size_t comp = completed_.load();
    return fin > comp ? fin - comp : 0;
}

const TaskGraph& Scheduler::graph() const {
    return graph_;
}

void Scheduler::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto& [id, task] : tasks_) {
        task.state = TaskState::Pending;
        task.retry_count = 0;
        task.error_message.clear();
        task.result = std::any{};
    }
    completed_ = 0;
    finished_count_ = 0;
    dispatched_ = 0;
    failed_ = false;
}

HookRegistry& Scheduler::hooks() { return hooks_; }
const HookRegistry& Scheduler::hooks() const { return hooks_; }

void Scheduler::enable_metrics(bool enabled) { metrics_enabled_ = enabled; }
bool Scheduler::metrics_enabled() const { return metrics_enabled_; }

void Scheduler::cancel_all() {
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto& [id, task] : tasks_) {
        if (task.state == TaskState::Pending || task.state == TaskState::Ready) {
            task.mark_cancelled();

            HookContext ctx;
            ctx.task_id = id;
            ctx.task_name = task.name;
            ctx.state = TaskState::Cancelled;
            hooks_.fire(HookEvent::OnCancel, ctx);

            finished_count_.fetch_add(1);
        }
    }
}

bool Scheduler::has_failures() const {
    return failed_.load();
}

std::vector<TaskId> Scheduler::failed_tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TaskId> result;
    for (auto& [id, task] : tasks_) {
        if (task.state == TaskState::Failed) result.push_back(id);
    }
    return result;
}

std::vector<TaskId> Scheduler::completed_tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TaskId> result;
    for (auto& [id, task] : tasks_) {
        if (task.state == TaskState::Completed) result.push_back(id);
    }
    return result;
}

// Shared task dispatch logic — submits a single task to the pool (must hold mtx_)
void Scheduler::dispatch_task_locked(TaskId id) {
    auto it = tasks_.find(id);
    if (it == tasks_.end()) return;
    auto& task = it->second;
    task.state = TaskState::Ready;
    dispatched_.fetch_add(1);

    pool_->submit_void([this, id]() {
        TaskFunction work_fn;
        std::optional<Duration> task_timeout;
        std::string task_name;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            auto it = tasks_.find(id);
            if (it == tasks_.end()) return;
            if (it->second.state == TaskState::Cancelled) {
                on_task_complete_internal(id);
                return;
            }
            it->second.mark_running();
            work_fn = it->second.work;
            task_timeout = it->second.timeout;
            task_name = it->second.name;
        }

        // Fire BeforeExecute hook
        {
            HookContext ctx;
            ctx.task_id = id;
            ctx.task_name = task_name;
            ctx.state = TaskState::Running;
            hooks_.fire(HookEvent::BeforeExecute, ctx);
        }

        // Register with watchdog for timeout enforcement
        if (task_timeout && watchdog_) {
            auto deadline = Clock::now() + *task_timeout;
            watchdog_->watch(id, deadline, [this, task_name](TaskId tid) {
                {
                    std::lock_guard<std::mutex> lock(mtx_);
                    auto it = tasks_.find(tid);
                    if (it != tasks_.end() && it->second.state == TaskState::Running) {
                        it->second.mark_failed("Task timed out");
                    }
                }

                // Fire OnTimeout hook
                HookContext ctx;
                ctx.task_id = tid;
                ctx.task_name = task_name;
                ctx.state = TaskState::Failed;
                ctx.error_message = "Task timed out";
                hooks_.fire(HookEvent::OnTimeout, ctx);

                on_task_failed(tid);
            });
        }

        try {
            std::any result;
            if (work_fn) result = work_fn();

            // Unregister from watchdog on success
            if (watchdog_) watchdog_->unwatch(id);

            Duration elapsed;
            {
                std::lock_guard<std::mutex> lock(mtx_);
                // Check if watchdog already marked it failed
                if (tasks_[id].state == TaskState::Running) {
                    tasks_[id].mark_completed(std::move(result));
                    elapsed = tasks_[id].execution_time();
                } else {
                    return; // already handled by watchdog
                }
            }

            // Fire AfterExecute hook
            {
                HookContext ctx;
                ctx.task_id = id;
                ctx.task_name = task_name;
                ctx.state = TaskState::Completed;
                ctx.elapsed = elapsed;
                hooks_.fire(HookEvent::AfterExecute, ctx);
            }

            on_task_complete(id);
        } catch (const std::exception& e) {
            if (watchdog_) watchdog_->unwatch(id);
            Duration elapsed;
            {
                std::lock_guard<std::mutex> lock(mtx_);
                if (tasks_[id].state == TaskState::Running) {
                    tasks_[id].mark_failed(e.what());
                    elapsed = tasks_[id].execution_time();
                } else {
                    return;
                }
            }

            // Fire OnFailure hook
            {
                HookContext ctx;
                ctx.task_id = id;
                ctx.task_name = task_name;
                ctx.state = TaskState::Failed;
                ctx.error_message = e.what();
                ctx.elapsed = elapsed;
                hooks_.fire(HookEvent::OnFailure, ctx);
            }

            on_task_failed(id);
        }
    });
}

// Initial dispatch: scan all tasks for root nodes (no predecessors)
void Scheduler::dispatch_ready_tasks() {
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto& [id, task] : tasks_) {
        if (task.state != TaskState::Pending) continue;
        if (!all_predecessors_done_locked(id)) continue;
        dispatch_task_locked(id);
    }
}

// Targeted dispatch after a task completes: only check its successors
void Scheduler::dispatch_successors(TaskId completed_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!graph_.has_node(completed_id)) return;
    // Only check direct successors of the completed task
    for (auto& [succ, _] : graph_.successors_raw(completed_id)) {
        auto it = tasks_.find(succ);
        if (it == tasks_.end() || it->second.state != TaskState::Pending) continue;
        if (all_predecessors_done_locked(succ)) {
            dispatch_task_locked(succ);
        }
    }
}

void Scheduler::on_task_complete(TaskId id) {
    completed_.fetch_add(1);
    finished_count_.fetch_add(1);

    if (metrics_enabled_) {
        auto& mc = MetricsCollector::instance();
        mc.increment("tasks.completed");

        std::lock_guard<std::mutex> lock(mtx_);
        auto it = tasks_.find(id);
        if (it != tasks_.end()) {
            double ms = std::chrono::duration<double, std::milli>(
                it->second.execution_time()).count();
            mc.record_histogram("task.duration", ms);
        }
    }

    dispatch_successors(id);
    done_cv_.notify_all();
}

void Scheduler::on_task_failed(TaskId id) {
    failed_ = true;
    finished_count_.fetch_add(1);

    if (metrics_enabled_) {
        auto& mc = MetricsCollector::instance();
        mc.increment("tasks.failed");

        std::lock_guard<std::mutex> lock(mtx_);
        auto it = tasks_.find(id);
        if (it != tasks_.end()) {
            double ms = std::chrono::duration<double, std::milli>(
                it->second.execution_time()).count();
            mc.record_histogram("task.duration", ms);
        }
    }

    if (config_.failure_policy == FailurePolicy::FailFast) {
        cancel_all();
        done_cv_.notify_all();
        return;
    }

    if (config_.failure_policy == FailurePolicy::CancelDependents) {
        cancel_descendants(id);
    }

    dispatch_successors(id);
    done_cv_.notify_all();
}

void Scheduler::cancel_descendants(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto desc = graph_.descendants(id);
    for (TaskId d : desc) {
        auto it = tasks_.find(d);
        if (it != tasks_.end() &&
            (it->second.state == TaskState::Pending ||
             it->second.state == TaskState::Ready)) {
            it->second.mark_cancelled();
            finished_count_.fetch_add(1);
        }
    }
}

bool Scheduler::all_predecessors_done(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    return all_predecessors_done_locked(id);
}

bool Scheduler::all_predecessors_done_locked(TaskId id) const {
    // Use direct incoming set access instead of allocating a sorted vector
    const auto& incoming = graph_.incoming_set(id);
    for (TaskId p : incoming) {
        auto it = tasks_.find(p);
        if (it == tasks_.end()) continue;
        if (it->second.state != TaskState::Completed &&
            it->second.state != TaskState::Cancelled) {
            return false;
        }
    }
    return true;
}

void Scheduler::on_task_complete_internal(TaskId id) {
    finished_count_.fetch_add(1);
    completed_.fetch_add(1);
    done_cv_.notify_all();
}

} // namespace titanqueue
