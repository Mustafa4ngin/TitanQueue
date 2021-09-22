#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>

namespace titanqueue {

class CountdownLatch {
public:
    explicit CountdownLatch(int count);

    void count_down();
    void wait();
    bool wait_for(Duration timeout);
    int current_count() const;
    bool is_released() const;

private:
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    int count_;
};

class Barrier {
public:
    explicit Barrier(int num_threads);

    void arrive_and_wait();
    bool arrive_and_wait_for(Duration timeout);
    int waiting_count() const;
    uint64_t generation() const;

private:
    mutable std::mutex mtx_;
    std::condition_variable cv_;
    int total_;
    int waiting_;
    std::atomic<uint64_t> generation_{0};
};

class OnceFlag {
public:
    OnceFlag() = default;

    template <typename F>
    void call_once(F&& fn);

    bool has_run() const { return done_.load(); }

private:
    std::mutex mtx_;
    std::atomic<bool> done_{false};
};

template <typename F>
void OnceFlag::call_once(F&& fn) {
    if (done_.load()) return;
    std::lock_guard<std::mutex> lock(mtx_);
    if (done_.load()) return;
    fn();
    done_ = true;
}

class SpinLock {
public:
    void lock();
    bool try_lock();
    void unlock();
    bool is_locked() const;

private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
    std::atomic<bool> locked_{false};  // non-destructive query flag
};

} // namespace titanqueue
