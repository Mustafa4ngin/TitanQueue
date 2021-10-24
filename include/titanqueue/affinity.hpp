#pragma once
#include "common.hpp"
#include <unordered_map>
#include <vector>
#include <mutex>
#include <random>
#include <algorithm>
#include <atomic>
#include <string>
#include <functional>

namespace titanqueue {

/// Strategy for assigning tasks to workers.
enum class AffinityStrategy : uint8_t {
    Sticky,       // Prefer the same worker the task last ran on
    RoundRobin,   // Distribute tasks evenly across workers in order
    Random,       // Assign tasks to random workers
    LeastLoaded   // Assign to the worker with the fewest pending tasks
};

inline const char* affinity_strategy_str(AffinityStrategy s) {
    switch (s) {
        case AffinityStrategy::Sticky:      return "Sticky";
        case AffinityStrategy::RoundRobin:  return "RoundRobin";
        case AffinityStrategy::Random:      return "Random";
        case AffinityStrategy::LeastLoaded: return "LeastLoaded";
    }
    return "Unknown";
}

/// Tracks worker load information for LeastLoaded strategy.
struct WorkerLoad {
    size_t worker_id = 0;
    uint64_t pending_tasks = 0;
    uint64_t completed_tasks = 0;
};

/// Manages the mapping of tasks to preferred workers based on affinity strategy.
class WorkerAffinityMap {
public:
    WorkerAffinityMap() = default;

    /// Record that a task was executed on a specific worker.
    void record_execution(TaskId task_id, size_t worker_id);

    /// Get the preferred worker for a task (based on Sticky strategy).
    /// Returns -1 if no preference recorded.
    int preferred_worker(TaskId task_id) const;

    /// Check if a task has an affinity preference.
    bool has_preference(TaskId task_id) const;

    /// Remove affinity for a task.
    void remove(TaskId task_id);

    /// Clear all mappings.
    void clear();

    /// Number of stored affinity mappings.
    size_t size() const;

    /// Get all task IDs with affinity mappings.
    std::vector<TaskId> tasks() const;

    /// Get the worker ID for a specific task.
    size_t worker_for(TaskId task_id) const;

private:
    mutable std::mutex mtx_;
    std::unordered_map<TaskId, size_t> task_worker_map_;
};

/// Policy that decides which worker to assign a task to.
class AffinityPolicy {
public:
    explicit AffinityPolicy(AffinityStrategy strategy = AffinityStrategy::RoundRobin,
                            size_t num_workers = 4);

    /// Select a worker for a task.
    /// @param task_id The task to assign.
    /// @param num_workers Total number of available workers.
    /// @param worker_loads Current load per worker (for LeastLoaded).
    /// @return The index of the selected worker.
    size_t select_worker(TaskId task_id, size_t num_workers,
                         const std::vector<WorkerLoad>& worker_loads = {});

    /// Get the current strategy.
    AffinityStrategy strategy() const;

    /// Change the strategy.
    void set_strategy(AffinityStrategy strategy);

    /// Access the internal affinity map (for Sticky strategy).
    WorkerAffinityMap& affinity_map();
    const WorkerAffinityMap& affinity_map() const;

    /// Record that a task was executed on a worker (updates sticky map).
    void record_execution(TaskId task_id, size_t worker_id);

    struct AffinityStats {
        uint64_t total_assignments = 0;
        uint64_t sticky_hits = 0;
        uint64_t sticky_misses = 0;
    };

    AffinityStats stats() const;
    void reset_stats();

private:
    AffinityStrategy strategy_;
    size_t num_workers_;
    WorkerAffinityMap affinity_map_;
    mutable std::mutex mtx_;
    std::atomic<size_t> round_robin_counter_{0};
    std::mt19937 rng_{42};
    mutable AffinityStats stats_;
};

} // namespace titanqueue
