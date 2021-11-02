#include <titanqueue/bulkhead.hpp>

namespace titanqueue {

void Bulkhead::create_partition(const std::string& name, size_t max_concurrent) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (partitions_.count(name))
        throw TitanError("Partition already exists: " + name);
    partitions_[name] = {name, max_concurrent, 0, 0, 0};
    cv_map_[name] = std::make_shared<std::condition_variable>();
}

bool Bulkhead::try_acquire(const std::string& partition) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    if (it == partitions_.end())
        throw TitanError("Partition not found: " + partition);
    if (it->second.current < it->second.max_concurrent) {
        it->second.current++;
        it->second.total_acquired++;
        return true;
    }
    it->second.total_rejected++;
    return false;
}

void Bulkhead::acquire(const std::string& partition) {
    std::unique_lock<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    if (it == partitions_.end())
        throw TitanError("Partition not found: " + partition);

    auto& cv = cv_map_[partition];
    cv->wait(lock, [&it] {
        return it->second.current < it->second.max_concurrent;
    });
    it->second.current++;
    it->second.total_acquired++;
}

bool Bulkhead::acquire_for(const std::string& partition, Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    if (it == partitions_.end())
        throw TitanError("Partition not found: " + partition);

    auto& cv = cv_map_[partition];
    if (!cv->wait_for(lock, timeout, [&it] {
        return it->second.current < it->second.max_concurrent;
    })) {
        it->second.total_rejected++;
        return false;
    }
    it->second.current++;
    it->second.total_acquired++;
    return true;
}

void Bulkhead::release(const std::string& partition) {
    std::shared_ptr<std::condition_variable> cv;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = partitions_.find(partition);
        if (it == partitions_.end()) return;
        if (it->second.current > 0) it->second.current--;
        auto cv_it = cv_map_.find(partition);
        if (cv_it != cv_map_.end()) cv = cv_it->second;
    }
    // Notify only the partition's waiters
    if (cv) cv->notify_one();
}

size_t Bulkhead::current_usage(const std::string& partition) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    return (it != partitions_.end()) ? it->second.current : 0;
}

size_t Bulkhead::max_concurrent(const std::string& partition) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    if (it == partitions_.end())
        throw TitanError("Partition not found: " + partition);
    return it->second.max_concurrent;
}

size_t Bulkhead::available(const std::string& partition) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = partitions_.find(partition);
    if (it == partitions_.end()) return 0;
    return it->second.max_concurrent - it->second.current;
}

bool Bulkhead::has_partition(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mtx_);
    return partitions_.count(name) > 0;
}

size_t Bulkhead::partition_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return partitions_.size();
}

void Bulkhead::remove_partition(const std::string& name) {
    std::lock_guard<std::mutex> lock(mtx_);
    partitions_.erase(name);
    cv_map_.erase(name);
}

Bulkhead::PartitionStats Bulkhead::partition_stats(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = partitions_.find(name);
    if (it == partitions_.end())
        throw TitanError("Partition not found: " + name);
    auto& p = it->second;
    return {p.name, p.max_concurrent, p.current, p.total_acquired, p.total_rejected};
}

std::vector<Bulkhead::PartitionStats> Bulkhead::all_stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<PartitionStats> result;
    for (auto& [_, p] : partitions_) {
        result.push_back({p.name, p.max_concurrent, p.current,
                         p.total_acquired, p.total_rejected});
    }
    return result;
}

} // namespace titanqueue
