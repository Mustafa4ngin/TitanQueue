#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <string>
#include <functional>
#include <queue>
#include <chrono>

namespace titanqueue {

class Semaphore {
public:
    explicit Semaphore(int count) : count_(count), initial_(count) {}

    void acquire();
    bool try_acquire();
    bool try_acquire_for(Duration timeout);
    void release();

    int available() const;
    int initial_count() const { return initial_; }

private:
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    int count_;
    int initial_;
};

class ResourceLimiter {
public:
    ResourceLimiter() = default;

    void register_resource(const std::string& name, int max_concurrent);
    bool has_resource(const std::string& name) const;

    void acquire(const std::string& name);
    bool try_acquire(const std::string& name);
    bool try_acquire_for(const std::string& name, Duration timeout);
    void release(const std::string& name);

    int available(const std::string& name) const;
    int limit(const std::string& name) const;

    struct ResourceStats {
        std::string name;
        int limit;
        int available;
        uint64_t total_acquisitions;
        uint64_t total_waits;
        uint64_t total_timeouts;
    };

    ResourceStats resource_stats(const std::string& name) const;
    std::vector<ResourceStats> all_stats() const;
    size_t resource_count() const;
    void unregister_resource(const std::string& name);

private:
    struct ResourceData {
        std::unique_ptr<Semaphore> sem;
        std::string name;
        std::atomic<uint64_t> acquisitions{0};
        std::atomic<uint64_t> waits{0};
        std::atomic<uint64_t> timeouts{0};
    };

    mutable std::mutex reg_mtx_;
    std::unordered_map<std::string, std::unique_ptr<ResourceData>> resources_;

    ResourceData& get_resource(const std::string& name);
    const ResourceData& get_resource(const std::string& name) const;
};

class ResourceGuard {
public:
    ResourceGuard(ResourceLimiter& limiter, const std::string& resource)
        : limiter_(limiter), resource_(resource) {
        limiter_.acquire(resource_);
    }

    ~ResourceGuard() {
        limiter_.release(resource_);
    }

    ResourceGuard(const ResourceGuard&) = delete;
    ResourceGuard& operator=(const ResourceGuard&) = delete;

private:
    ResourceLimiter& limiter_;
    const std::string& resource_;  // ref instead of copy — limiter outlives guard
};

} // namespace titanqueue
