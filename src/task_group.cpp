#include <titanqueue/task_group.hpp>

namespace titanqueue {

TaskGroup::TaskGroup(const std::string& name) : name_(name) {}

void TaskGroup::add(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    all_.insert(id);
}

void TaskGroup::add(const std::vector<TaskId>& ids) {
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto id : ids) all_.insert(id);
}

void TaskGroup::remove(TaskId id) {
    std::lock_guard<std::mutex> lock(mtx_);
    all_.erase(id);
    completed_.erase(id);
    failed_.erase(id);
    errors_.erase(id);
}

void TaskGroup::mark_completed(TaskId id) {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (all_.count(id) == 0) return;
        completed_.insert(id);
    }
    check_all_done();
    cv_.notify_all();
}

void TaskGroup::mark_failed(TaskId id, const std::string& error) {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (all_.count(id) == 0) return;
        failed_.insert(id);
        if (!error.empty()) errors_[id] = error;
    }
    check_all_done();
    cv_.notify_all();
}

void TaskGroup::wait() {
    std::unique_lock<std::mutex> lock(mtx_);
    cv_.wait(lock, [this] {
        return completed_.size() + failed_.size() >= all_.size();
    });
}

bool TaskGroup::wait_for(Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    return cv_.wait_for(lock, timeout, [this] {
        return completed_.size() + failed_.size() >= all_.size();
    });
}

void TaskGroup::cancel() {
    cancelled_ = true;
    cv_.notify_all();
}

bool TaskGroup::is_cancelled() const {
    return cancelled_.load();
}

size_t TaskGroup::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return all_.size();
}

size_t TaskGroup::completed_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return completed_.size();
}

size_t TaskGroup::failed_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return failed_.size();
}

size_t TaskGroup::pending_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return all_.size() - completed_.size() - failed_.size();
}

bool TaskGroup::all_done() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return completed_.size() + failed_.size() >= all_.size();
}

bool TaskGroup::has_failures() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return !failed_.empty();
}

const std::string& TaskGroup::name() const { return name_; }

std::vector<TaskId> TaskGroup::tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return {all_.begin(), all_.end()};
}

std::vector<TaskId> TaskGroup::completed_tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return {completed_.begin(), completed_.end()};
}

std::vector<TaskId> TaskGroup::failed_tasks() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return {failed_.begin(), failed_.end()};
}

std::unordered_map<TaskId, std::string> TaskGroup::errors() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return errors_;
}

void TaskGroup::on_all_done(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(mtx_);
    done_callbacks_.push_back(std::move(callback));
}

void TaskGroup::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    completed_.clear();
    failed_.clear();
    errors_.clear();
    cancelled_ = false;
    done_callbacks_.clear();
}

void TaskGroup::check_all_done() {
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (completed_.size() + failed_.size() < all_.size()) return;
        callbacks = done_callbacks_;
    }
    for (auto& cb : callbacks) {
        if (cb) { try { cb(); } catch (...) {} }
    }
}

} // namespace titanqueue
