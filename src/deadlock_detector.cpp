#include <titanqueue/deadlock_detector.hpp>
#include <queue>
#include <sstream>

namespace titanqueue {

void DeadlockDetector::record_acquire(ThreadId thread, const std::string& resource) {
    std::lock_guard<std::mutex> lock(mtx_);
    holds_[thread].insert(resource);
    resource_owner_[resource] = thread;
    // Clear any wait record since we got the resource
    waits_for_.erase(thread);
}

void DeadlockDetector::record_release(ThreadId thread, const std::string& resource) {
    std::lock_guard<std::mutex> lock(mtx_);
    holds_[thread].erase(resource);
    if (holds_[thread].empty()) holds_.erase(thread);
    resource_owner_.erase(resource);
}

void DeadlockDetector::record_wait(ThreadId thread, const std::string& resource) {
    std::lock_guard<std::mutex> lock(mtx_);
    waits_for_[thread] = resource;
}

void DeadlockDetector::clear_wait(ThreadId thread) {
    std::lock_guard<std::mutex> lock(mtx_);
    waits_for_.erase(thread);
}

std::vector<DeadlockDetector::ThreadId> DeadlockDetector::detect_cycle() const {
    std::lock_guard<std::mutex> lock(mtx_);

    // Build wait-for graph: thread A waits for resource R, held by thread B
    // So there's an edge A -> B
    std::unordered_map<ThreadId, ThreadId> wait_graph;

    for (auto& [thread, resource] : waits_for_) {
        auto it = resource_owner_.find(resource);
        if (it != resource_owner_.end() && it->second != thread) {
            wait_graph[thread] = it->second;
        }
    }

    // DFS for cycle detection
    std::unordered_set<ThreadId> visited;
    std::unordered_set<ThreadId> in_stack;

    for (auto& [start, _] : wait_graph) {
        if (visited.count(start)) continue;

        std::vector<ThreadId> path;
        ThreadId cur = start;

        while (true) {
            if (in_stack.count(cur)) {
                // Found cycle — extract it
                std::vector<ThreadId> cycle;
                for (size_t i = 0; i < path.size(); ++i) {
                    if (path[i] == cur) {
                        for (size_t j = i; j < path.size(); ++j) {
                            cycle.push_back(path[j]);
                        }
                        cycle.push_back(cur);
                        return cycle;
                    }
                }
                return {cur};
            }

            if (visited.count(cur)) break;

            visited.insert(cur);
            in_stack.insert(cur);
            path.push_back(cur);

            auto it = wait_graph.find(cur);
            if (it == wait_graph.end()) break;
            cur = it->second;
        }

        for (auto t : path) in_stack.erase(t);
    }

    return {};
}

bool DeadlockDetector::has_deadlock() const {
    return !detect_cycle().empty();
}

std::vector<std::string> DeadlockDetector::held_by(ThreadId thread) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = holds_.find(thread);
    if (it == holds_.end()) return {};
    return {it->second.begin(), it->second.end()};
}

DeadlockDetector::ThreadId DeadlockDetector::holder_of(const std::string& resource) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = resource_owner_.find(resource);
    return (it != resource_owner_.end()) ? it->second : 0;
}

std::string DeadlockDetector::waiting_for(ThreadId thread) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = waits_for_.find(thread);
    return (it != waits_for_.end()) ? it->second : "";
}

void DeadlockDetector::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    holds_.clear();
    resource_owner_.clear();
    waits_for_.clear();
}

size_t DeadlockDetector::thread_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::unordered_set<ThreadId> all;
    for (auto& [t, _] : holds_) all.insert(t);
    for (auto& [t, _] : waits_for_) all.insert(t);
    return all.size();
}

size_t DeadlockDetector::resource_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return resource_owner_.size();
}

DeadlockDetector::ThreadId DeadlockDetector::current_thread_id() {
    std::hash<std::thread::id> hasher;
    return static_cast<ThreadId>(hasher(std::this_thread::get_id()));
}

// --- DetectedResourceGuard ---

DetectedResourceGuard::DetectedResourceGuard(
    DeadlockDetector& detector, const std::string& resource)
    : detector_(detector), resource_(resource),
      thread_id_(DeadlockDetector::current_thread_id()) {
    detector_.record_wait(thread_id_, resource_);
    // In a real system, the actual lock acquisition happens here
    detector_.record_acquire(thread_id_, resource_);
}

DetectedResourceGuard::~DetectedResourceGuard() {
    detector_.record_release(thread_id_, resource_);
}

} // namespace titanqueue
