#pragma once
#include "common.hpp"
#include "result.hpp"
#include <any>
#include <functional>
#include <string>
#include <memory>

namespace titanqueue {

using TaskFunction = std::function<std::any()>;

struct TaskDescriptor {
    TaskId id = INVALID_TASK_ID;
    std::string name;
    TaskPriority priority = TaskPriority::Normal;
    TaskFunction work;
    std::optional<Duration> timeout;
    int max_retries = 0;
    std::string resource_group;

    TaskState state = TaskState::Pending;
    int retry_count = 0;
    std::any result;
    std::string error_message;
    TimePoint created_at;
    TimePoint started_at;
    TimePoint finished_at;

    TaskDescriptor() : created_at(Clock::now()) {}

    TaskDescriptor(TaskId id_, std::string name_, TaskFunction fn,
                   TaskPriority prio = TaskPriority::Normal)
        : id(id_), name(std::move(name_)), priority(prio),
          work(std::move(fn)), created_at(Clock::now()) {}

    Duration execution_time() const {
        if (state == TaskState::Running) return Clock::now() - started_at;
        if (state == TaskState::Completed || state == TaskState::Failed)
            return finished_at - started_at;
        return Duration::zero();
    }

    bool is_terminal() const {
        return state == TaskState::Completed ||
               state == TaskState::Failed ||
               state == TaskState::Cancelled;
    }

    Duration wait_time() const {
        if (state == TaskState::Pending) return Clock::now() - created_at;
        return started_at - created_at;
    }

    bool has_timeout() const { return timeout.has_value(); }
    bool is_timed_out() const {
        if (!has_timeout() || state != TaskState::Running) return false;
        return (Clock::now() - started_at) > *timeout;
    }

    bool can_retry() const {
        return retry_count < max_retries;
    }

    void mark_running() {
        state = TaskState::Running;
        started_at = Clock::now();
    }

    void mark_completed(std::any res) {
        state = TaskState::Completed;
        result = std::move(res);
        finished_at = Clock::now();
    }

    void mark_failed(const std::string& msg) {
        state = TaskState::Failed;
        error_message = msg;
        finished_at = Clock::now();
    }

    void mark_cancelled() {
        state = TaskState::Cancelled;
        finished_at = Clock::now();
    }

    void mark_retrying() {
        state = TaskState::Retrying;
        ++retry_count;
        error_message.clear();
    }
};

class TaskBuilder {
public:
    explicit TaskBuilder(IdGenerator& gen) : gen_(gen) {
        desc_.id = gen_.next();
    }

    TaskBuilder& name(std::string n) {
        desc_.name = std::move(n);
        return *this;
    }

    TaskBuilder& work(TaskFunction fn) {
        desc_.work = std::move(fn);
        return *this;
    }

    TaskBuilder& priority(TaskPriority p) {
        desc_.priority = p;
        return *this;
    }

    TaskBuilder& timeout(Duration d) {
        desc_.timeout = d;
        return *this;
    }

    TaskBuilder& max_retries(int n) {
        desc_.max_retries = n;
        return *this;
    }

    TaskBuilder& resource_group(std::string rg) {
        desc_.resource_group = std::move(rg);
        return *this;
    }

    TaskDescriptor build() { return std::move(desc_); }
    TaskId id() const { return desc_.id; }

private:
    IdGenerator& gen_;
    TaskDescriptor desc_;
};

} // namespace titanqueue
