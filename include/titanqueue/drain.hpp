#pragma once
#include "common.hpp"
#include "thread_pool.hpp"
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <chrono>

namespace titanqueue {

/// Manages graceful shutdown of task execution. Allows in-flight tasks
/// to complete while rejecting new submissions.
class DrainController {
public:
    enum class DrainState : uint8_t {
        Running,    // Normal operation
        Draining,   // Rejecting new tasks, waiting for in-flight to complete
        Drained     // All tasks complete, safe to shutdown
    };

    DrainController();

    /// Begin graceful drain. New task submissions will be rejected.
    void begin_drain();

    /// Begin drain with a timeout. If tasks don't complete in time,
    /// returns false (force-stop may be needed).
    bool drain_for(Duration timeout);

    /// Wait for drain to complete (all in-flight tasks finished).
    void wait_drained();

    /// Cancel drain and return to running state.
    void cancel_drain();

    /// Check if currently draining.
    bool is_draining() const;

    /// Check if fully drained.
    bool is_drained() const;

    /// Check if new tasks should be accepted.
    bool accepts_new_tasks() const;

    /// Get current state.
    DrainState state() const;

    /// Track a task starting execution.
    void task_started();

    /// Track a task completing execution.
    void task_finished();

    /// Number of in-flight tasks.
    size_t in_flight_count() const;

    /// Register a callback for when drain completes.
    void on_drain_complete(std::function<void()> callback);

    struct DrainStats {
        uint64_t tasks_completed_during_drain = 0;
        uint64_t tasks_rejected_during_drain = 0;
        Duration drain_duration = Duration::zero();
    };

    DrainStats stats() const;

private:
    void check_drain_complete();

    mutable std::mutex mtx_;
    std::condition_variable cv_;
    std::atomic<DrainState> state_{DrainState::Running};
    std::atomic<size_t> in_flight_{0};
    TimePoint drain_start_;
    std::vector<std::function<void()>> callbacks_;
    mutable DrainStats stats_;
};

inline const char* drain_state_str(DrainController::DrainState s) {
    switch (s) {
        case DrainController::DrainState::Running:  return "Running";
        case DrainController::DrainState::Draining: return "Draining";
        case DrainController::DrainState::Drained:  return "Drained";
    }
    return "Unknown";
}

} // namespace titanqueue
