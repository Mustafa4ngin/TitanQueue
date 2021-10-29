#pragma once
#include "common.hpp"
#include <thread>
#include <vector>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include <future>
#include <random>
#include <tuple>

namespace titanqueue {

class WorkStealingDeque {
public:
    void push_bottom(std::function<void()> task);
    std::function<void()> pop_bottom();
    std::function<void()> steal();
    size_t size() const;
    bool empty() const;
    bool likely_empty() const;  // lock-free hint for steal avoidance

private:
    mutable std::mutex mtx_;
    std::deque<std::function<void()>> deque_;
    std::atomic<size_t> size_hint_{0};  // approximate size to avoid lock on empty
};

struct WorkerStats {
    std::atomic<uint64_t> tasks_executed{0};
    std::atomic<uint64_t> tasks_stolen{0};
    std::atomic<uint64_t> steal_attempts{0};
    std::atomic<uint64_t> steal_failures{0};
    std::atomic<uint64_t> idle_cycles{0};
};

class ThreadPool {
public:
    explicit ThreadPool(size_t num_threads = 0);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <typename F, typename... Args>
    auto submit(F&& f, Args&&... args)
        -> std::future<typename std::invoke_result<F, Args...>::type>;

    void submit_void(std::function<void()> task);

    /// Submit a task with priority. High-priority tasks go to the front of
    /// the global queue and are picked up before normal tasks.
    void submit_priority(std::function<void()> task, bool high_priority = true);

    /// Typed submit with priority.
    template <typename F, typename... Args>
    auto submit_high(F&& f, Args&&... args)
        -> std::future<typename std::invoke_result<F, Args...>::type>;

    void wait_all();
    void shutdown();

    size_t thread_count() const;
    size_t pending_tasks() const;
    bool is_running() const;
    bool is_idle() const;

    struct PoolStats {
        uint64_t total_tasks_executed = 0;
        uint64_t total_steals = 0;
        uint64_t total_steal_attempts = 0;
        uint64_t total_steal_failures = 0;
        size_t active_threads = 0;
    };

    PoolStats stats() const;
    const WorkerStats& worker_stats(size_t idx) const;

private:
    void worker_loop(size_t worker_id);
    bool try_steal(size_t thief_id, std::function<void()>& task);

    std::vector<std::thread> workers_;
    std::vector<std::unique_ptr<WorkStealingDeque>> queues_;
    std::vector<std::unique_ptr<WorkerStats>> worker_stats_;

    mutable std::mutex global_mtx_;
    std::condition_variable cv_;
    std::condition_variable done_cv_;  // notified when pending_ reaches 0
    std::deque<std::function<void()>> global_queue_;

    std::atomic<bool> running_{true};
    std::atomic<size_t> active_workers_{0};
    std::atomic<uint64_t> pending_{0};
    std::atomic<uint64_t> next_queue_{0};
};

template <typename F, typename... Args>
auto ThreadPool::submit(F&& f, Args&&... args)
    -> std::future<typename std::invoke_result<F, Args...>::type>
{
    using RetType = typename std::invoke_result<F, Args...>::type;
    auto task = std::make_shared<std::packaged_task<RetType()>>(
        [fn = std::forward<F>(f),
         tup = std::make_tuple(std::forward<Args>(args)...)]() mutable -> RetType {
            return std::apply(std::move(fn), std::move(tup));
        });
    auto future = task->get_future();

    ++pending_;
    size_t target = next_queue_.fetch_add(1) % queues_.size();
    queues_[target]->push_bottom([task]() { (*task)(); });

    cv_.notify_one();
    return future;
}

template <typename F, typename... Args>
auto ThreadPool::submit_high(F&& f, Args&&... args)
    -> std::future<typename std::invoke_result<F, Args...>::type>
{
    using RetType = typename std::invoke_result<F, Args...>::type;
    auto task = std::make_shared<std::packaged_task<RetType()>>(
        [fn = std::forward<F>(f),
         tup = std::make_tuple(std::forward<Args>(args)...)]() mutable -> RetType {
            return std::apply(std::move(fn), std::move(tup));
        });
    auto future = task->get_future();

    ++pending_;
    {
        std::lock_guard<std::mutex> lock(global_mtx_);
        global_queue_.push_front([task]() { (*task)(); });
    }
    cv_.notify_one();
    return future;
}

} // namespace titanqueue
