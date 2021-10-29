#include <titanqueue/thread_pool.hpp>
#include <cassert>

namespace titanqueue {

// --- WorkStealingDeque ---

void WorkStealingDeque::push_bottom(std::function<void()> task) {
    std::lock_guard<std::mutex> lock(mtx_);
    deque_.push_back(std::move(task));
    size_hint_.store(deque_.size(), std::memory_order_relaxed);
}

std::function<void()> WorkStealingDeque::pop_bottom() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (deque_.empty()) return nullptr;
    auto task = std::move(deque_.back());
    deque_.pop_back();
    size_hint_.store(deque_.size(), std::memory_order_relaxed);
    return task;
}

std::function<void()> WorkStealingDeque::steal() {
    // Fast path: skip lock if queue is likely empty
    if (size_hint_.load(std::memory_order_relaxed) == 0) return nullptr;
    std::lock_guard<std::mutex> lock(mtx_);
    if (deque_.empty()) return nullptr;
    auto task = std::move(deque_.front());
    deque_.pop_front();
    size_hint_.store(deque_.size(), std::memory_order_relaxed);
    return task;
}

size_t WorkStealingDeque::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return deque_.size();
}

bool WorkStealingDeque::empty() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return deque_.empty();
}

bool WorkStealingDeque::likely_empty() const {
    return size_hint_.load(std::memory_order_relaxed) == 0;
}

// --- ThreadPool ---

ThreadPool::ThreadPool(size_t num_threads) {
    if (num_threads == 0) {
        num_threads = std::thread::hardware_concurrency();
        if (num_threads == 0) num_threads = 2;
    }

    for (size_t i = 0; i < num_threads; ++i) {
        queues_.push_back(std::make_unique<WorkStealingDeque>());
        worker_stats_.push_back(std::make_unique<WorkerStats>());
    }

    for (size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back(&ThreadPool::worker_loop, this, i);
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::submit_void(std::function<void()> task) {
    if (!running_) return;
    ++pending_;
    size_t target = next_queue_.fetch_add(1) % queues_.size();
    queues_[target]->push_bottom(std::move(task));
    cv_.notify_one();
}

void ThreadPool::submit_priority(std::function<void()> task, bool high_priority) {
    if (!running_) return;
    ++pending_;
    if (high_priority) {
        // High priority: push to front of global queue so it's picked first
        std::lock_guard<std::mutex> lock(global_mtx_);
        global_queue_.push_front(std::move(task));
    } else {
        // Normal priority: push to a worker queue via round-robin
        size_t target = next_queue_.fetch_add(1) % queues_.size();
        queues_[target]->push_bottom(std::move(task));
    }
    cv_.notify_one();
}

void ThreadPool::wait_all() {
    std::unique_lock<std::mutex> lock(global_mtx_);
    done_cv_.wait(lock, [this] { return pending_.load() == 0; });
}

void ThreadPool::shutdown() {
    if (!running_.exchange(false)) return;
    cv_.notify_all();
    for (auto& w : workers_) {
        if (w.joinable()) w.join();
    }
}

size_t ThreadPool::thread_count() const {
    return workers_.size();
}

size_t ThreadPool::pending_tasks() const {
    return pending_.load();
}

bool ThreadPool::is_running() const {
    return running_.load();
}

bool ThreadPool::is_idle() const {
    return pending_.load() == 0 && active_workers_.load() == 0;
}

ThreadPool::PoolStats ThreadPool::stats() const {
    PoolStats ps;
    for (size_t i = 0; i < worker_stats_.size(); ++i) {
        ps.total_tasks_executed += worker_stats_[i]->tasks_executed.load();
        ps.total_steals += worker_stats_[i]->tasks_stolen.load();
        ps.total_steal_attempts += worker_stats_[i]->steal_attempts.load();
        ps.total_steal_failures += worker_stats_[i]->steal_failures.load();
    }
    ps.active_threads = active_workers_.load();
    return ps;
}

const WorkerStats& ThreadPool::worker_stats(size_t idx) const {
    return *worker_stats_.at(idx);
}

void ThreadPool::worker_loop(size_t worker_id) {
    std::mt19937 rng(static_cast<unsigned>(worker_id * 7919 + 1));

    uint64_t local_idle = 0;

    while (running_) {
        std::function<void()> task;

        // Try own queue first
        task = queues_[worker_id]->pop_bottom();

        // Try global queue
        if (!task) {
            std::lock_guard<std::mutex> lock(global_mtx_);
            if (!global_queue_.empty()) {
                task = std::move(global_queue_.front());
                global_queue_.pop_front();
            }
        }

        // Try stealing from another worker
        if (!task) {
            if (try_steal(worker_id, task)) {
                worker_stats_[worker_id]->tasks_stolen.fetch_add(1);
            }
        }

        if (task) {
            // Flush local idle counter before executing
            if (local_idle > 0) {
                worker_stats_[worker_id]->idle_cycles.fetch_add(local_idle);
                local_idle = 0;
            }
            active_workers_.fetch_add(1);
            worker_stats_[worker_id]->tasks_executed.fetch_add(1);
            try {
                task();
            } catch (...) {
                // Task exceptions are captured by packaged_task
            }
            active_workers_.fetch_sub(1);
            if (pending_.fetch_sub(1) == 1) {
                {
                    std::lock_guard<std::mutex> lk(global_mtx_);
                }
                done_cv_.notify_all();
            }
        } else {
            ++local_idle;
            std::unique_lock<std::mutex> lock(global_mtx_);
            cv_.wait_for(lock, std::chrono::milliseconds(1), [this, worker_id] {
                return !running_ || !queues_[worker_id]->empty() ||
                       !global_queue_.empty();
            });
        }
    }

    // Flush remaining idle count on shutdown
    if (local_idle > 0) {
        worker_stats_[worker_id]->idle_cycles.fetch_add(local_idle);
    }
}

bool ThreadPool::try_steal(size_t thief_id, std::function<void()>& task) {
    size_t n = queues_.size();
    if (n <= 1) return false;

    worker_stats_[thief_id]->steal_attempts.fetch_add(1);

    // Round-robin starting from a random victim
    size_t start = (thief_id + 1) % n;
    for (size_t i = 0; i < n - 1; ++i) {
        size_t victim = (start + i) % n;
        task = queues_[victim]->steal();
        if (task) return true;
    }

    worker_stats_[thief_id]->steal_failures.fetch_add(1);
    return false;
}

} // namespace titanqueue
