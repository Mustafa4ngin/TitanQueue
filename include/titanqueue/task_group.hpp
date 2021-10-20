#pragma once
#include "common.hpp"
#include "task.hpp"
#include <vector>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <functional>
#include <string>

namespace titanqueue {

/// Groups tasks for collective wait, cancel, and status operations.
/// A task group can span multiple schedulers or standalone tasks.
class TaskGroup {
public:
    explicit TaskGroup(const std::string& name = "");

    /// Add a task ID to the group.
    void add(TaskId id);

    /// Add multiple task IDs.
    void add(const std::vector<TaskId>& ids);

    /// Remove a task from the group.
    void remove(TaskId id);

    /// Mark a task as completed.
    void mark_completed(TaskId id);

    /// Mark a task as failed.
    void mark_failed(TaskId id, const std::string& error = "");

    /// Wait until all tasks in the group are finished (completed, failed, or cancelled).
    void wait();

    /// Wait with a timeout. Returns true if all finished.
    bool wait_for(Duration timeout);

    /// Cancel all pending tasks in the group (sets a cancelled flag).
    void cancel();

    /// Check if cancellation was requested.
    bool is_cancelled() const;

    /// Number of tasks in the group.
    size_t size() const;

    /// Number of completed tasks.
    size_t completed_count() const;

    /// Number of failed tasks.
    size_t failed_count() const;

    /// Number of pending (not yet finished) tasks.
    size_t pending_count() const;

    /// Check if all tasks are finished.
    bool all_done() const;

    /// Check if any task has failed.
    bool has_failures() const;

    /// Get the name of the group.
    const std::string& name() const;

    /// Get all task IDs in the group.
    std::vector<TaskId> tasks() const;

    /// Get IDs of completed tasks.
    std::vector<TaskId> completed_tasks() const;

    /// Get IDs of failed tasks.
    std::vector<TaskId> failed_tasks() const;

    /// Get error messages for failed tasks.
    std::unordered_map<TaskId, std::string> errors() const;

    /// Register a callback when all tasks complete.
    void on_all_done(std::function<void()> callback);

    /// Reset the group to initial state.
    void reset();

private:
    void check_all_done();

    std::string name_;
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    std::unordered_set<TaskId> all_;
    std::unordered_set<TaskId> completed_;
    std::unordered_set<TaskId> failed_;
    std::unordered_map<TaskId, std::string> errors_;
    std::atomic<bool> cancelled_{false};
    std::vector<std::function<void()>> done_callbacks_;
};

} // namespace titanqueue
