#include <titanqueue/affinity.hpp>

namespace titanqueue {

// --- WorkerAffinityMap ---

void WorkerAffinityMap::record_execution(TaskId task_id, size_t worker_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    task_worker_map_[task_id] = worker_id;
}

int WorkerAffinityMap::preferred_worker(TaskId task_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = task_worker_map_.find(task_id);
    if (it == task_worker_map_.end()) return -1;
    return static_cast<int>(it->second);
}

bool WorkerAffinityMap::has_preference(TaskId task_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    return task_worker_map_.count(task_id) > 0;
}

void WorkerAffinityMap::remove(TaskId task_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    task_worker_map_.erase(task_id);
}

void WorkerAffinityMap::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    task_worker_map_.clear();
}

size_t WorkerAffinityMap::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return task_worker_map_.size();
}

std::vector<TaskId> WorkerAffinityMap::tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TaskId> result;
    result.reserve(task_worker_map_.size());
    for (auto& [id, _] : task_worker_map_) {
        result.push_back(id);
    }
    return result;
}

size_t WorkerAffinityMap::worker_for(TaskId task_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = task_worker_map_.find(task_id);
    if (it == task_worker_map_.end()) {
        throw TitanError("No affinity mapping for task " + std::to_string(task_id));
    }
    return it->second;
}

// --- AffinityPolicy ---

AffinityPolicy::AffinityPolicy(AffinityStrategy strategy, size_t num_workers)
    : strategy_(strategy), num_workers_(num_workers) {}

size_t AffinityPolicy::select_worker(TaskId task_id, size_t num_workers,
                                      const std::vector<WorkerLoad>& worker_loads) {
    if (num_workers == 0) num_workers = 1;

    // Query affinity map outside policy lock to avoid nested locking
    int pref = -1;
    AffinityStrategy strat;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        strat = strategy_;
    }

    if (strat == AffinityStrategy::Sticky) {
        pref = affinity_map_.preferred_worker(task_id);
    }

    std::lock_guard<std::mutex> lock(mtx_);
    stats_.total_assignments++;

    switch (strat) {
        case AffinityStrategy::Sticky: {
            if (pref >= 0 && static_cast<size_t>(pref) < num_workers) {
                stats_.sticky_hits++;
                return static_cast<size_t>(pref);
            }
            stats_.sticky_misses++;
            return round_robin_counter_.fetch_add(1) % num_workers;
        }

        case AffinityStrategy::RoundRobin: {
            return round_robin_counter_.fetch_add(1) % num_workers;
        }

        case AffinityStrategy::Random: {
            std::uniform_int_distribution<size_t> dist(0, num_workers - 1);
            return dist(rng_);
        }

        case AffinityStrategy::LeastLoaded: {
            if (worker_loads.empty()) {
                return round_robin_counter_.fetch_add(1) % num_workers;
            }
            size_t min_idx = 0;
            uint64_t min_load = worker_loads[0].pending_tasks;
            for (size_t i = 1; i < worker_loads.size() && i < num_workers; ++i) {
                if (worker_loads[i].pending_tasks < min_load) {
                    min_load = worker_loads[i].pending_tasks;
                    min_idx = i;
                }
            }
            return min_idx;
        }
    }

    return 0;
}

AffinityStrategy AffinityPolicy::strategy() const {
    return strategy_;
}

void AffinityPolicy::set_strategy(AffinityStrategy strategy) {
    std::lock_guard<std::mutex> lock(mtx_);
    strategy_ = strategy;
}

WorkerAffinityMap& AffinityPolicy::affinity_map() {
    return affinity_map_;
}

const WorkerAffinityMap& AffinityPolicy::affinity_map() const {
    return affinity_map_;
}

void AffinityPolicy::record_execution(TaskId task_id, size_t worker_id) {
    affinity_map_.record_execution(task_id, worker_id);
}

AffinityPolicy::AffinityStats AffinityPolicy::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

void AffinityPolicy::reset_stats() {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_ = {};
}

} // namespace titanqueue
