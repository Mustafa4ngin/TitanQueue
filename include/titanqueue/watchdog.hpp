#pragma once
#include "common.hpp"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <functional>
#include <atomic>
#include <vector>
#include <chrono>

namespace titanqueue {

/// Monitors running tasks for timeout violations.
/// Runs a background thread that periodically checks task deadlines
/// and invokes a callback when a task exceeds its allowed duration.
class TimeoutWatchdog {
public:
    using TimeoutCallback = std::function<void(TaskId)>;

    explicit TimeoutWatchdog(Duration check_interval = std::chrono::milliseconds(50));
    ~TimeoutWatchdog();

    TimeoutWatchdog(const TimeoutWatchdog&) = delete;
    TimeoutWatchdog& operator=(const TimeoutWatchdog&) = delete;

    /// Register a task with a deadline. The callback is invoked if the task
    /// is still running after the deadline.
    void watch(TaskId id, TimePoint deadline, TimeoutCallback cb);

    /// Remove a task from monitoring (called when task completes normally).
    void unwatch(TaskId id);

    /// Start the watchdog thread.
    void start();

    /// Stop the watchdog thread gracefully.
    void stop();

    /// Returns true if the watchdog is running.
    bool is_running() const;

    /// Number of tasks currently being monitored.
    size_t watched_count() const;

    struct WatchdogStats {
        uint64_t timeouts_triggered = 0;
        uint64_t tasks_watched = 0;
        uint64_t tasks_completed = 0;
        uint64_t check_cycles = 0;
    };

    WatchdogStats stats() const;
    void reset_stats();

private:
    void run();

    struct WatchEntry {
        TaskId id;
        TimePoint deadline;
        TimeoutCallback callback;
    };

    Duration check_interval_;
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    std::unordered_map<TaskId, WatchEntry> entries_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    mutable WatchdogStats stats_;
};

} // namespace titanqueue
