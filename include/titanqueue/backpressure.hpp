#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include <deque>

namespace titanqueue {

/// Strategy for handling backpressure when the queue is full.
enum class BackpressureStrategy : uint8_t {
    Block,      // Block the submitter until space is available
    DropOldest, // Drop the oldest item in the queue
    DropNewest, // Drop the newly submitted item
    Reject      // Throw an error
};

/// Bounded queue with configurable backpressure strategy.
/// Controls the rate at which tasks can be submitted to prevent
/// overwhelming the thread pool.
template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(size_t capacity,
                          BackpressureStrategy strategy = BackpressureStrategy::Block);

    /// Push an item. Behavior depends on the strategy when full.
    /// @return true if the item was accepted, false if dropped.
    bool push(T item);

    /// Push with a timeout (only for Block strategy).
    bool push_for(T item, Duration timeout);

    /// Pop an item. Blocks if empty.
    T pop();

    /// Try to pop without blocking.
    bool try_pop(T& item);

    /// Pop with a timeout.
    bool pop_for(T& item, Duration timeout);

    /// Current number of items in the queue.
    size_t size() const;

    /// Maximum capacity.
    size_t capacity() const;

    /// Check if the queue is full.
    bool is_full() const;

    /// Check if the queue is empty.
    bool is_empty() const;

    /// Close the queue — no more pushes, pops drain remaining items.
    void close();

    /// Check if closed.
    bool is_closed() const;

    struct QueueStats {
        uint64_t total_pushed = 0;
        uint64_t total_popped = 0;
        uint64_t total_dropped = 0;
        uint64_t total_rejected = 0;
        uint64_t total_blocked = 0;
    };

    QueueStats stats() const;

private:
    size_t capacity_;
    BackpressureStrategy strategy_;
    std::deque<T> queue_;
    mutable std::mutex mtx_;
    std::condition_variable not_full_;
    std::condition_variable not_empty_;
    std::atomic<bool> closed_{false};
    mutable QueueStats stats_;
};

// --- Implementation ---

template <typename T>
BoundedQueue<T>::BoundedQueue(size_t capacity, BackpressureStrategy strategy)
    : capacity_(capacity), strategy_(strategy) {}

template <typename T>
bool BoundedQueue<T>::push(T item) {
    std::unique_lock<std::mutex> lock(mtx_);
    if (closed_) return false;

    if (queue_.size() >= capacity_) {
        switch (strategy_) {
            case BackpressureStrategy::Block:
                stats_.total_blocked++;
                not_full_.wait(lock, [this] {
                    return queue_.size() < capacity_ || closed_.load();
                });
                if (closed_) return false;
                break;

            case BackpressureStrategy::DropOldest:
                queue_.pop_front();
                stats_.total_dropped++;
                break;

            case BackpressureStrategy::DropNewest:
                stats_.total_dropped++;
                return false;

            case BackpressureStrategy::Reject:
                stats_.total_rejected++;
                throw TitanError("Queue is full (capacity: " + std::to_string(capacity_) + ")");
        }
    }

    queue_.push_back(std::move(item));
    stats_.total_pushed++;
    not_empty_.notify_one();
    return true;
}

template <typename T>
bool BoundedQueue<T>::push_for(T item, Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    if (closed_) return false;

    if (queue_.size() >= capacity_) {
        if (strategy_ != BackpressureStrategy::Block) {
            lock.unlock();
            return push(std::move(item));
        }
        stats_.total_blocked++;
        if (!not_full_.wait_for(lock, timeout, [this] {
            return queue_.size() < capacity_ || closed_.load();
        })) {
            return false;
        }
        if (closed_) return false;
    }

    queue_.push_back(std::move(item));
    stats_.total_pushed++;
    not_empty_.notify_one();
    return true;
}

template <typename T>
T BoundedQueue<T>::pop() {
    std::unique_lock<std::mutex> lock(mtx_);
    not_empty_.wait(lock, [this] { return !queue_.empty() || closed_.load(); });
    if (queue_.empty()) throw TitanError("Queue closed and empty");
    T item = std::move(queue_.front());
    queue_.pop_front();
    stats_.total_popped++;
    not_full_.notify_one();
    return item;
}

template <typename T>
bool BoundedQueue<T>::try_pop(T& item) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (queue_.empty()) return false;
    item = std::move(queue_.front());
    queue_.pop_front();
    stats_.total_popped++;
    not_full_.notify_one();
    return true;
}

template <typename T>
bool BoundedQueue<T>::pop_for(T& item, Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    if (!not_empty_.wait_for(lock, timeout, [this] {
        return !queue_.empty() || closed_.load();
    })) {
        return false;
    }
    if (queue_.empty()) return false;
    item = std::move(queue_.front());
    queue_.pop_front();
    stats_.total_popped++;
    not_full_.notify_one();
    return true;
}

template <typename T>
size_t BoundedQueue<T>::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return queue_.size();
}

template <typename T>
size_t BoundedQueue<T>::capacity() const { return capacity_; }

template <typename T>
bool BoundedQueue<T>::is_full() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return queue_.size() >= capacity_;
}

template <typename T>
bool BoundedQueue<T>::is_empty() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return queue_.empty();
}

template <typename T>
void BoundedQueue<T>::close() {
    closed_ = true;
    not_full_.notify_all();
    not_empty_.notify_all();
}

template <typename T>
bool BoundedQueue<T>::is_closed() const { return closed_.load(); }

template <typename T>
typename BoundedQueue<T>::QueueStats BoundedQueue<T>::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

} // namespace titanqueue
