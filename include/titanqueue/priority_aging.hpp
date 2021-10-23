#pragma once
#include "common.hpp"
#include <unordered_map>
#include <mutex>
#include <chrono>
#include <vector>
#include <algorithm>

namespace titanqueue {

/// Prevents task starvation by gradually increasing the priority
/// of tasks that have been waiting too long. Tasks that sit in
/// the queue beyond an aging threshold get their priority boosted.
class PriorityAger {
public:
    struct AgingConfig {
        Duration aging_interval;
        int max_boost;
        AgingConfig()
            : aging_interval(std::chrono::seconds(5)), max_boost(3) {}
        AgingConfig(Duration interval, int boost)
            : aging_interval(interval), max_boost(boost) {}
    };

    explicit PriorityAger(const AgingConfig& config = AgingConfig{});

    /// Register a task with its enqueue time and initial priority.
    void register_task(TaskId id, TaskPriority initial_priority);

    /// Get the effective (aged) priority for a task.
    TaskPriority effective_priority(TaskId id) const;

    /// Update all priorities based on wait time. Call periodically.
    /// Returns the number of tasks that were boosted.
    size_t age_all();

    /// Remove a task (when it starts running or is cancelled).
    void remove(TaskId id);

    /// Number of tracked tasks.
    size_t tracked_count() const;

    /// Total number of boosts applied.
    uint64_t total_boosts() const;

    /// Clear all tracking.
    void clear();

private:
    struct TrackedTask {
        TaskId id;
        TaskPriority initial_priority;
        TaskPriority current_priority;
        TimePoint registered_at;
        int boost_count = 0;
    };

    AgingConfig config_;
    mutable std::mutex mtx_;
    std::unordered_map<TaskId, TrackedTask> tasks_;
    uint64_t total_boosts_ = 0;
};

} // namespace titanqueue
