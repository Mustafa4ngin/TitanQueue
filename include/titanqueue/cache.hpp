#pragma once
#include "common.hpp"
#include <unordered_map>
#include <unordered_set>
#include <list>
#include <any>
#include <mutex>
#include <optional>
#include <functional>
#include <vector>

namespace titanqueue {

enum class EvictionPolicy {
    LRU,
    FIFO,
    None
};

class ResultCache {
public:
    explicit ResultCache(size_t max_size = 1024,
                         EvictionPolicy policy = EvictionPolicy::LRU);

    void put(TaskId id, std::any value);

    /// Put a value with a time-to-live. Entry expires after TTL.
    void put(TaskId id, std::any value, Duration ttl);

    std::optional<std::any> get(TaskId id);
    bool has(TaskId id) const;
    void invalidate(TaskId id);
    void invalidate_with_dependents(TaskId id,
                                     const std::unordered_map<TaskId, std::vector<TaskId>>& deps);
    void clear();
    size_t size() const;
    size_t max_size() const;
    void resize(size_t new_max);
    bool is_full() const;

    void register_dependency(TaskId dependent, TaskId dependency);
    void invalidate_cascade(TaskId changed_id);

    struct CacheStats {
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint64_t evictions = 0;
        uint64_t invalidations = 0;
        uint64_t puts = 0;
        double hit_rate() const {
            uint64_t total = hits + misses;
            return total > 0 ? static_cast<double>(hits) / total : 0.0;
        }
    };

    /// Remove all expired entries.
    size_t cleanup_expired();

    /// Number of entries with TTL set.
    size_t ttl_count() const;

    CacheStats stats() const;
    void reset_stats();

private:
    void evict_one();
    void touch(TaskId id);

    struct CacheEntry {
        TaskId id;
        std::any value;
        std::optional<TimePoint> expires_at;
    };

    bool is_expired(const CacheEntry& entry) const;

    size_t max_size_;
    EvictionPolicy policy_;

    std::list<CacheEntry> entries_;
    std::unordered_map<TaskId, std::list<CacheEntry>::iterator> lookup_;

    std::unordered_map<TaskId, std::unordered_set<TaskId>> dep_graph_;
    std::unordered_map<TaskId, std::unordered_set<TaskId>> reverse_deps_;

    mutable std::mutex mtx_;
    mutable CacheStats stats_;
};

} // namespace titanqueue
