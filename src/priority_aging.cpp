#include <titanqueue/priority_aging.hpp>

namespace titanqueue {

PriorityAger::PriorityAger(const AgingConfig& config) : config_(config) {}

void PriorityAger::register_task(TaskId id, TaskPriority initial_priority) {
    std::lock_guard<std::mutex> lock(mtx_);
    tasks_[id] = {id, initial_priority, initial_priority, Clock::now(), 0};
}

TaskPriority PriorityAger::effective_priority(TaskId id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(id);
    if (it == tasks_.end()) return TaskPriority::Normal;
    return it->second.current_priority;
}

size_t PriorityAger::age_all() {
    std::lock_guard<std::mutex> lock(mtx_);
    auto now = Clock::now();
    size_t boosted = 0;

    for (auto& [id, task] : tasks_) {
        auto elapsed = now - task.registered_at;
        int expected_boosts = static_cast<int>(
            elapsed / config_.aging_interval);

        if (expected_boosts > config_.max_boost) {
            expected_boosts = config_.max_boost;
        }

        while (task.boost_count < expected_boosts) {
            int current = static_cast<int>(task.current_priority);
            if (current < static_cast<int>(TaskPriority::Critical)) {
                task.current_priority = static_cast<TaskPriority>(current + 1);
                task.boost_count++;
                total_boosts_++;
                boosted++;
            } else {
                break;
            }
        }
    }

    return boosted;
}

void PriorityAger::remove(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    tasks_.erase(id);
}

size_t PriorityAger::tracked_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return tasks_.size();
}

uint64_t PriorityAger::total_boosts() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return total_boosts_;
}

void PriorityAger::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    tasks_.clear();
    total_boosts_ = 0;
}

} // namespace titanqueue
