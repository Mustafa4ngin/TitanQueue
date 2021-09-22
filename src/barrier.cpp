#include <titanqueue/barrier.hpp>

namespace titanqueue {

// --- CountdownLatch ---

CountdownLatch::CountdownLatch(int count) : count_(count) {
    if (count < 0) throw TitanError("CountdownLatch count must be >= 0");
}

void CountdownLatch::count_down() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (count_ > 0) {
        --count_;
        if (count_ == 0) cv_.notify_all();
    }
}

void CountdownLatch::wait() {
    std::unique_lock<std::mutex> lock(mtx_);
    cv_.wait(lock, [this] { return count_ == 0; });
}

bool CountdownLatch::wait_for(Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    return cv_.wait_for(lock, timeout, [this] { return count_ == 0; });
}

int CountdownLatch::current_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return count_;
}

bool CountdownLatch::is_released() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return count_ == 0;
}

// --- Barrier ---

Barrier::Barrier(int num_threads)
    : total_(num_threads), waiting_(0) {
    if (num_threads <= 0)
        throw TitanError("Barrier requires positive thread count");
}

void Barrier::arrive_and_wait() {
    std::unique_lock<std::mutex> lock(mtx_);
    uint64_t gen = generation_.load();
    ++waiting_;
    if (waiting_ >= total_) {
        waiting_ = 0;
        generation_.fetch_add(1);
        cv_.notify_all();
    } else {
        cv_.wait(lock, [this, gen] { return generation_.load() != gen; });
    }
}

bool Barrier::arrive_and_wait_for(Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    uint64_t gen = generation_.load();
    ++waiting_;
    if (waiting_ >= total_) {
        waiting_ = 0;
        generation_.fetch_add(1);
        cv_.notify_all();
        return true;
    }
    return cv_.wait_for(lock, timeout,
                        [this, gen] { return generation_.load() != gen; });
}

int Barrier::waiting_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return waiting_;
}

uint64_t Barrier::generation() const {
    return generation_.load();
}

// --- SpinLock ---

void SpinLock::lock() {
    while (flag_.test_and_set(std::memory_order_acquire)) {
        // spin
    }
    locked_.store(true, std::memory_order_relaxed);
}

bool SpinLock::try_lock() {
    bool acquired = !flag_.test_and_set(std::memory_order_acquire);
    if (acquired) locked_.store(true, std::memory_order_relaxed);
    return acquired;
}

void SpinLock::unlock() {
    locked_.store(false, std::memory_order_relaxed);
    flag_.clear(std::memory_order_release);
}

bool SpinLock::is_locked() const {
    return locked_.load(std::memory_order_relaxed);
}

} // namespace titanqueue
