#include <titanqueue/cron.hpp>
#include <algorithm>

namespace titanqueue {

CronScheduler::CronScheduler() = default;

CronScheduler::~CronScheduler() {
    stop();
}

uint64_t CronScheduler::schedule(const std::string& name, Duration interval,
                                  std::function<void()> work) {
    std::lock_guard<std::mutex> lock(mtx_);
    uint64_t id = next_id_++;
    CronJob job;
    job.id = id;
    job.name = name;
    job.interval = interval;
    job.work = std::move(work);
    job.next_run = Clock::now() + interval;
    jobs_[id] = std::move(job);
    cv_.notify_one();
    return id;
}

uint64_t CronScheduler::schedule_delayed(const std::string& name,
                                           Duration initial_delay,
                                           Duration interval,
                                           std::function<void()> work) {
    std::lock_guard<std::mutex> lock(mtx_);
    uint64_t id = next_id_++;
    CronJob job;
    job.id = id;
    job.name = name;
    job.interval = interval;
    job.work = std::move(work);
    job.next_run = Clock::now() + initial_delay;
    jobs_[id] = std::move(job);
    cv_.notify_one();
    return id;
}

void CronScheduler::remove(uint64_t job_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    jobs_.erase(job_id);
}

void CronScheduler::set_enabled(uint64_t job_id, bool enabled) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = jobs_.find(job_id);
    if (it != jobs_.end()) {
        it->second.enabled = enabled;
    }
}

void CronScheduler::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread(&CronScheduler::run, this);
}

void CronScheduler::stop() {
    if (!running_.exchange(false)) return;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool CronScheduler::is_running() const {
    return running_.load();
}

size_t CronScheduler::job_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return jobs_.size();
}

CronJob CronScheduler::job_info(uint64_t job_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = jobs_.find(job_id);
    if (it == jobs_.end()) throw TaskNotFoundError(job_id);
    return it->second;
}

std::vector<CronJob> CronScheduler::all_jobs() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<CronJob> result;
    for (auto& [_, job] : jobs_) result.push_back(job);
    return result;
}

void CronScheduler::trigger(uint64_t job_id) {
    std::function<void()> work;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = jobs_.find(job_id);
        if (it == jobs_.end()) return;
        work = it->second.work;
    }
    if (work) {
        try { work(); } catch (...) {}
    }
}

void CronScheduler::run() {
    while (running_) {
        std::vector<std::pair<uint64_t, std::function<void()>>> ready;

        {
            std::unique_lock<std::mutex> lock(mtx_);

            // Single pass: find earliest next_run AND collect due jobs
            auto now = Clock::now();
            TimePoint earliest = now + std::chrono::seconds(1);
            for (auto& [id, job] : jobs_) {
                if (!job.enabled) continue;
                if (now >= job.next_run) {
                    ready.emplace_back(id, job.work);
                } else if (job.next_run < earliest) {
                    earliest = job.next_run;
                }
            }

            if (ready.empty() && earliest > now) {
                cv_.wait_until(lock, earliest, [this] {
                    return !running_.load();
                });
                if (!running_) break;
                // Re-check after wakeup
                now = Clock::now();
                for (auto& [id, job] : jobs_) {
                    if (job.enabled && now >= job.next_run) {
                        ready.emplace_back(id, job.work);
                    }
                }
            }
        }

        if (ready.empty()) continue;

        // Execute outside the lock, then batch-update stats
        struct JobResult { uint64_t id; TimePoint start; Duration dur; bool success; };
        std::vector<JobResult> results;
        results.reserve(ready.size());

        for (auto& [id, work] : ready) {
            auto start = Clock::now();
            bool success = true;
            try {
                if (work) work();
            } catch (...) {
                success = false;
            }
            results.push_back({id, start, Clock::now() - start, success});
        }

        // Single lock acquisition for all stat updates
        std::lock_guard<std::mutex> lock(mtx_);
        for (auto& r : results) {
            auto it = jobs_.find(r.id);
            if (it != jobs_.end()) {
                it->second.run_count++;
                it->second.last_run = r.start;
                it->second.last_duration = r.dur;
                it->second.next_run = r.start + it->second.interval;
                if (!r.success) it->second.failure_count++;
            }
        }
    }
}

} // namespace titanqueue
