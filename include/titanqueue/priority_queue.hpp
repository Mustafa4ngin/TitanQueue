#pragma once
#include "common.hpp"
#include <vector>
#include <unordered_map>
#include <functional>
#include <mutex>
#include <optional>

namespace titanqueue {

template <typename T, typename Compare = std::less<T>>
class IndexedPriorityQueue {
public:
    explicit IndexedPriorityQueue(Compare comp = Compare())
        : comp_(comp) {}

    void push(TaskId id, T priority);
    std::pair<TaskId, T> pop();
    std::optional<std::pair<TaskId, T>> try_pop();
    void update(TaskId id, T new_priority);
    void remove(TaskId id);
    bool contains(TaskId id) const;
    T priority_of(TaskId id) const;
    size_t size() const;
    bool empty() const;
    void clear();
    std::pair<TaskId, T> peek() const;

private:
    struct Entry {
        TaskId id;
        T priority;
    };

    void sift_up(size_t idx);
    void sift_down(size_t idx);
    void swap_entries(size_t a, size_t b);
    bool higher_priority(size_t a, size_t b) const;

    std::vector<Entry> heap_;
    std::unordered_map<TaskId, size_t> index_map_;
    Compare comp_;
};

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::push(TaskId id, T priority) {
    if (index_map_.count(id))
        throw TitanError("Duplicate key in priority queue: " + std::to_string(id));
    heap_.push_back({id, std::move(priority)});
    index_map_[id] = heap_.size() - 1;
    sift_up(heap_.size() - 1);
}

template <typename T, typename Compare>
std::pair<TaskId, T> IndexedPriorityQueue<T, Compare>::pop() {
    if (heap_.empty()) throw TitanError("Priority queue is empty");
    auto top = std::make_pair(heap_[0].id, std::move(heap_[0].priority));
    index_map_.erase(heap_[0].id);

    if (heap_.size() > 1) {
        heap_[0] = std::move(heap_.back());
        heap_.pop_back();
        index_map_[heap_[0].id] = 0;
        sift_down(0);
    } else {
        heap_.pop_back();
    }
    return top;
}

template <typename T, typename Compare>
std::optional<std::pair<TaskId, T>> IndexedPriorityQueue<T, Compare>::try_pop() {
    if (heap_.empty()) return std::nullopt;
    return pop();
}

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::update(TaskId id, T new_priority) {
    auto it = index_map_.find(id);
    if (it == index_map_.end())
        throw TaskNotFoundError(id);
    size_t idx = it->second;
    T old = std::move(heap_[idx].priority);
    heap_[idx].priority = std::move(new_priority);
    if (comp_(heap_[idx].priority, old)) {
        sift_up(idx);
    } else {
        sift_down(idx);
    }
}

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::remove(TaskId id) {
    auto it = index_map_.find(id);
    if (it == index_map_.end()) return;
    size_t idx = it->second;
    index_map_.erase(it);

    if (idx == heap_.size() - 1) {
        heap_.pop_back();
        return;
    }

    heap_[idx] = std::move(heap_.back());
    heap_.pop_back();
    index_map_[heap_[idx].id] = idx;
    sift_up(idx);
    sift_down(idx);
}

template <typename T, typename Compare>
bool IndexedPriorityQueue<T, Compare>::contains(TaskId id) const {
    return index_map_.count(id) > 0;
}

template <typename T, typename Compare>
T IndexedPriorityQueue<T, Compare>::priority_of(TaskId id) const {
    auto it = index_map_.find(id);
    if (it == index_map_.end()) throw TaskNotFoundError(id);
    return heap_[it->second].priority;
}

template <typename T, typename Compare>
size_t IndexedPriorityQueue<T, Compare>::size() const { return heap_.size(); }

template <typename T, typename Compare>
bool IndexedPriorityQueue<T, Compare>::empty() const { return heap_.empty(); }

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::clear() {
    heap_.clear();
    index_map_.clear();
}

template <typename T, typename Compare>
std::pair<TaskId, T> IndexedPriorityQueue<T, Compare>::peek() const {
    if (heap_.empty()) throw TitanError("Priority queue is empty");
    return {heap_[0].id, heap_[0].priority};
}

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::sift_up(size_t idx) {
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (higher_priority(idx, parent)) {
            swap_entries(idx, parent);
            idx = parent;
        } else {
            break;
        }
    }
}

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::sift_down(size_t idx) {
    size_t n = heap_.size();
    while (true) {
        size_t best = idx;
        size_t left = 2 * idx + 1;
        size_t right = 2 * idx + 2;
        if (left < n && higher_priority(left, best)) best = left;
        if (right < n && higher_priority(right, best)) best = right;
        if (best == idx) break;
        swap_entries(idx, best);
        idx = best;
    }
}

template <typename T, typename Compare>
void IndexedPriorityQueue<T, Compare>::swap_entries(size_t a, size_t b) {
    std::swap(heap_[a], heap_[b]);
    index_map_[heap_[a].id] = a;
    index_map_[heap_[b].id] = b;
}

template <typename T, typename Compare>
bool IndexedPriorityQueue<T, Compare>::higher_priority(size_t a, size_t b) const {
    return comp_(heap_[a].priority, heap_[b].priority);
}

} // namespace titanqueue
