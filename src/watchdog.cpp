#include <titanqueue/watchdog.hpp>
#include <algorithm>

namespace titanqueue {

TimeoutWatchdog::TimeoutWatchdog(Duration check_interval)
    : check_interval_(check_interval) {}

TimeoutWatchdog::~TimeoutWatchdog() {
    stop();
}

void TimeoutWatchdog::watch(TaskId id, TimePoint deadline, TimeoutCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    entries_[id] = {id, deadline, std::move(cb)};
    ++stats_.tasks_watched;
    cv_.notify_one();
}

void TimeoutWatchdog::unwatch(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    entries_.erase(id);
    ++stats_.tasks_completed;
}

void TimeoutWatchdog::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread(&TimeoutWatchdog::run, this);
}

void TimeoutWatchdog::stop() {
    if (!running_.exchange(false)) return;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool TimeoutWatchdog::is_running() const {
    return running_.load();
}

size_t TimeoutWatchdog::watched_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_.size();
}

TimeoutWatchdog::WatchdogStats TimeoutWatchdog::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

void TimeoutWatchdog::reset_stats() {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_ = {};
}

void TimeoutWatchdog::run() {
    while (running_) {
        std::vector<WatchEntry> timed_out;

        {
            std::unique_lock<std::mutex> lock(mtx_);
            cv_.wait_for(lock, check_interval_, [this] {
                return !running_.load();
            });

            if (!running_) break;

            ++stats_.check_cycles;

            auto now = Clock::now();
            for (auto it = entries_.begin(); it != entries_.end(); ) {
                if (now >= it->second.deadline) {
                    timed_out.push_back(std::move(it->second));
                    it = entries_.erase(it);
                    ++stats_.timeouts_triggered;
                } else {
                    ++it;
                }
            }
        }

        // Fire callbacks outside the lock to avoid deadlocks
        for (auto& entry : timed_out) {
            if (entry.callback) {
                entry.callback(entry.id);
            }
        }
    }
}

} // namespace titanqueue
