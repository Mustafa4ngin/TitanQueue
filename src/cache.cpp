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
        if (policy_ == EvictionPolicy::LRU) {
            entries_.splice(entries_.end(), entries_, it->second);
        }
        return;
    }

    while (entries_.size() >= max_size_ && !entries_.empty()) {
        evict_one();
    }

    entries_.push_back({id, std::move(value)});
    lookup_[id] = std::prev(entries_.end());
}

std::optional<std::any> ResultCache::get(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lookup_.find(id);
    if (it == lookup_.end()) {
        stats_.misses++;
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
    return lookup_.count(id) > 0;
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
