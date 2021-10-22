#pragma once
#include "common.hpp"
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <vector>
#include <string>
#include <thread>
#include <functional>
#include <algorithm>

namespace titanqueue {

/// Detects potential deadlocks in resource acquisition by tracking
/// wait-for relationships between threads and resources.
class DeadlockDetector {
public:
    using ThreadId = uint64_t;

    DeadlockDetector() = default;

    /// Record that a thread holds a resource.
    void record_acquire(ThreadId thread, const std::string& resource);

    /// Record that a thread released a resource.
    void record_release(ThreadId thread, const std::string& resource);

    /// Record that a thread is waiting for a resource.
    void record_wait(ThreadId thread, const std::string& resource);

    /// Clear a wait record (thread got the resource or gave up).
    void clear_wait(ThreadId thread);

    /// Check for deadlock cycles in the current wait-for graph.
    /// Returns a vector of thread IDs in the cycle (empty if no deadlock).
    std::vector<ThreadId> detect_cycle() const;

    /// Check if a deadlock exists.
    bool has_deadlock() const;

    /// Get all resources currently held by a thread.
    std::vector<std::string> held_by(ThreadId thread) const;

    /// Get the thread currently holding a resource (0 if not held).
    ThreadId holder_of(const std::string& resource) const;

    /// Get the resource a thread is waiting for (empty if not waiting).
    std::string waiting_for(ThreadId thread) const;

    /// Clear all tracking data.
    void clear();

    /// Number of tracked threads.
    size_t thread_count() const;

    /// Number of tracked resources.
    size_t resource_count() const;

    /// Convenience: get current thread ID as uint64.
    static ThreadId current_thread_id();

private:
    mutable std::mutex mtx_;

    // thread -> set of resources held
    std::unordered_map<ThreadId, std::unordered_set<std::string>> holds_;

    // resource -> thread that holds it
    std::unordered_map<std::string, ThreadId> resource_owner_;

    // thread -> resource it's waiting for
    std::unordered_map<ThreadId, std::string> waits_for_;
};

/// RAII guard that records resource acquisition with the deadlock detector.
class DetectedResourceGuard {
public:
    DetectedResourceGuard(DeadlockDetector& detector,
                          const std::string& resource);
    ~DetectedResourceGuard();

    DetectedResourceGuard(const DetectedResourceGuard&) = delete;
    DetectedResourceGuard& operator=(const DetectedResourceGuard&) = delete;

private:
    DeadlockDetector& detector_;
    std::string resource_;
    DeadlockDetector::ThreadId thread_id_;
};

} // namespace titanqueue
