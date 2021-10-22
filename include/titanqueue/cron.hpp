#pragma once
#include "common.hpp"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include <vector>
#include <unordered_map>
#include <chrono>
#include <string>

namespace titanqueue {

/// A recurring task entry in the cron scheduler.
struct CronJob {
    uint64_t id = 0;
    std::string name;
    Duration interval;
    std::function<void()> work;
    TimePoint next_run;
    bool enabled = true;
    uint64_t run_count = 0;
    uint64_t failure_count = 0;
    TimePoint last_run;
    Duration last_duration = Duration::zero();
};

/// Simple periodic/cron scheduler for recurring tasks.
/// Runs tasks at fixed intervals with configurable error handling.
class CronScheduler {
public:
    CronScheduler();
    ~CronScheduler();

    CronScheduler(const CronScheduler&) = delete;
    CronScheduler& operator=(const CronScheduler&) = delete;

    /// Schedule a recurring task.
    /// @return Job ID for later reference.
    uint64_t schedule(const std::string& name, Duration interval,
                      std::function<void()> work);

    /// Schedule with an initial delay before the first run.
    uint64_t schedule_delayed(const std::string& name, Duration initial_delay,
                               Duration interval, std::function<void()> work);

    /// Remove a scheduled job.
    void remove(uint64_t job_id);

    /// Enable/disable a job without removing it.
    void set_enabled(uint64_t job_id, bool enabled);

    /// Start the scheduler thread.
    void start();

    /// Stop the scheduler and wait for the thread to finish.
    void stop();

    /// Check if running.
    bool is_running() const;

    /// Number of active jobs.
    size_t job_count() const;

    /// Get info about a specific job.
    CronJob job_info(uint64_t job_id) const;

    /// Get info about all jobs.
    std::vector<CronJob> all_jobs() const;

    /// Trigger a job to run immediately (outside its normal schedule).
    void trigger(uint64_t job_id);

private:
    void run();

    mutable std::mutex mtx_;
    std::condition_variable cv_;
    std::unordered_map<uint64_t, CronJob> jobs_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    uint64_t next_id_ = 1;
};

} // namespace titanqueue
