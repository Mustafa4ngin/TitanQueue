#include <titanqueue/cache.hpp>
#include <queue>

namespace titanqueue {

ResultCache::ResultCache(size_t max_size, EvictionPolicy policy)
    : max_size_(max_size), policy_(policy) {}

void ResultCache::put(TaskId id, std::any value) {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_.puts++;

    auto it = lookup_.find(id);
    if (it != lookup_.end()) {
        it->second->value = std::move(value);
        it->second->expires_at = std::nullopt;
        if (policy_ == EvictionPolicy::LRU) {
            entries_.splice(entries_.end(), entries_, it->second);
        }
        return;
    }

    while (entries_.size() >= max_size_ && !entries_.empty()) {
        evict_one();
    }

    entries_.push_back({id, std::move(value), std::nullopt});
    lookup_[id] = std::prev(entries_.end());
}

void ResultCache::put(TaskId id, std::any value, Duration ttl) {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_.puts++;

    auto expires = Clock::now() + ttl;

    auto it = lookup_.find(id);
    if (it != lookup_.end()) {
        it->second->value = std::move(value);
        it->second->expires_at = expires;
        if (policy_ == EvictionPolicy::LRU) {
            entries_.splice(entries_.end(), entries_, it->second);
        }
        return;
    }

    while (entries_.size() >= max_size_ && !entries_.empty()) {
        evict_one();
    }

    entries_.push_back({id, std::move(value), expires});
    lookup_[id] = std::prev(entries_.end());
}

std::optional<std::any> ResultCache::get(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lookup_.find(id);
    if (it == lookup_.end()) {
        stats_.misses++;
        return std::nullopt;
    }

    // Check if expired
    if (is_expired(*it->second)) {
        entries_.erase(it->second);
        lookup_.erase(it);
        stats_.misses++;
        stats_.invalidations++;
        return std::nullopt;
    }

    stats_.hits++;
    if (policy_ == EvictionPolicy::LRU) {
        entries_.splice(entries_.end(), entries_, it->second);
    }
    return it->second->value;
}

bool ResultCache::has(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lookup_.find(id);
    if (it == lookup_.end()) return false;
    return !is_expired(*it->second);
}

void ResultCache::invalidate(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lookup_.find(id);
    if (it != lookup_.end()) {
        entries_.erase(it->second);
        lookup_.erase(it);
        stats_.invalidations++;
    }
}

void ResultCache::invalidate_with_dependents(
    TaskId id,
    const std::unordered_map<TaskId, std::vector<TaskId>>& deps) {

    std::lock_guard<std::mutex> lock(mtx_);
    std::queue<TaskId> bfs;
    std::unordered_set<TaskId> visited;
    bfs.push(id);

    while (!bfs.empty()) {
        TaskId cur = bfs.front();
        bfs.pop();
        if (visited.count(cur)) continue;
        visited.insert(cur);

        auto lit = lookup_.find(cur);
        if (lit != lookup_.end()) {
            entries_.erase(lit->second);
            lookup_.erase(lit);
            stats_.invalidations++;
        }

        auto dit = deps.find(cur);
        if (dit != deps.end()) {
            for (TaskId dep : dit->second) bfs.push(dep);
        }
    }
}

void ResultCache::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    entries_.clear();
    lookup_.clear();
}

size_t ResultCache::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_.size();
}

size_t ResultCache::max_size() const {
    return max_size_;
}

bool ResultCache::is_full() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_.size() >= max_size_;
}

void ResultCache::resize(size_t new_max) {
    std::lock_guard<std::mutex> lock(mtx_);
    max_size_ = new_max;
    while (entries_.size() > max_size_ && !entries_.empty()) {
        evict_one();
    }
}

void ResultCache::register_dependency(TaskId dependent, TaskId dependency) {
    std::lock_guard<std::mutex> lock(mtx_);
    dep_graph_[dependency].insert(dependent);
    reverse_deps_[dependent].insert(dependency);
}

void ResultCache::invalidate_cascade(TaskId changed_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::queue<TaskId> bfs;
    std::unordered_set<TaskId> visited;
    bfs.push(changed_id);

    while (!bfs.empty()) {
        TaskId cur = bfs.front();
        bfs.pop();
        if (visited.count(cur)) continue;
        visited.insert(cur);

        auto lit = lookup_.find(cur);
        if (lit != lookup_.end()) {
            entries_.erase(lit->second);
            lookup_.erase(lit);
            stats_.invalidations++;
        }

        auto dit = dep_graph_.find(cur);
        if (dit != dep_graph_.end()) {
            for (TaskId dep : dit->second) bfs.push(dep);
        }
    }
}

ResultCache::CacheStats ResultCache::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

void ResultCache::reset_stats() {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_ = {};
}

size_t ResultCache::cleanup_expired() {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t removed = 0;
    auto it = entries_.begin();
    while (it != entries_.end()) {
        if (is_expired(*it)) {
            lookup_.erase(it->id);
            it = entries_.erase(it);
            stats_.invalidations++;
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

size_t ResultCache::ttl_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t count = 0;
    for (auto& entry : entries_) {
        if (entry.expires_at.has_value()) ++count;
    }
    return count;
}

bool ResultCache::is_expired(const CacheEntry& entry) const {
    if (!entry.expires_at.has_value()) return false;
    return Clock::now() >= *entry.expires_at;
}

void ResultCache::evict_one() {
    if (entries_.empty()) return;
    auto& victim = entries_.front();
    lookup_.erase(victim.id);
    entries_.pop_front();
    stats_.evictions++;
}

void ResultCache::touch(TaskId id) {
    auto it = lookup_.find(id);
    if (it != lookup_.end() && policy_ == EvictionPolicy::LRU) {
        entries_.splice(entries_.end(), entries_, it->second);
    }
}

} // namespace titanqueue
