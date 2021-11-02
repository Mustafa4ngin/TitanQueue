#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <string>
#include <atomic>

namespace titanqueue {

/// Bulkhead pattern — isolates different workload types into separate
/// execution pools with independent concurrency limits.
/// Prevents one workload type from consuming all resources.
class Bulkhead {
public:
    struct PartitionConfig {
        std::string name;
        size_t max_concurrent;
    };

    Bulkhead() = default;

    /// Create a named partition with a concurrency limit.
    void create_partition(const std::string& name, size_t max_concurrent);

    /// Try to acquire a slot in a partition (non-blocking).
    bool try_acquire(const std::string& partition);

    /// Acquire a slot, blocking until available.
    void acquire(const std::string& partition);

    /// Acquire with timeout.
    bool acquire_for(const std::string& partition, Duration timeout);

    /// Release a slot back to the partition.
    void release(const std::string& partition);

    /// Current usage of a partition.
    size_t current_usage(const std::string& partition) const;

    /// Max concurrency of a partition.
    size_t max_concurrent(const std::string& partition) const;

    /// Available slots in a partition.
    size_t available(const std::string& partition) const;

    /// Check if a partition exists.
    bool has_partition(const std::string& name) const;

    /// Number of partitions.
    size_t partition_count() const;

    /// Remove a partition.
    void remove_partition(const std::string& name);

    struct PartitionStats {
        std::string name;
        size_t max_concurrent;
        size_t current_usage;
        uint64_t total_acquired;
        uint64_t total_rejected;
    };

    PartitionStats partition_stats(const std::string& name) const;
    std::vector<PartitionStats> all_stats() const;

private:
    struct Partition {
        std::string name;
        size_t max_concurrent;
        size_t current = 0;
        uint64_t total_acquired = 0;
        uint64_t total_rejected = 0;
    };

    mutable std::mutex mtx_;
    std::unordered_map<std::string, Partition> partitions_;
    // Per-partition CVs: avoids cross-partition spurious wakeups
    std::unordered_map<std::string, std::shared_ptr<std::condition_variable>> cv_map_;
};

/// RAII guard for bulkhead partition slot.
class BulkheadGuard {
public:
    BulkheadGuard(Bulkhead& bulkhead, const std::string& partition)
        : bulkhead_(bulkhead), partition_(partition) {
        bulkhead_.acquire(partition_);
    }

    ~BulkheadGuard() {
        bulkhead_.release(partition_);
    }

    BulkheadGuard(const BulkheadGuard&) = delete;
    BulkheadGuard& operator=(const BulkheadGuard&) = delete;

private:
    Bulkhead& bulkhead_;
    const std::string& partition_;
};

} // namespace titanqueue
