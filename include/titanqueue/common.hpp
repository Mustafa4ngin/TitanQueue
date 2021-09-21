#pragma once
#include <cstdint>
#include <string>
#include <functional>
#include <chrono>
#include <stdexcept>
#include <memory>
#include <vector>
#include <optional>
#include <variant>
#include <any>
#include <atomic>
#include <mutex>

namespace titanqueue {

using TaskId = uint64_t;
using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Duration = Clock::duration;

constexpr TaskId INVALID_TASK_ID = 0;
constexpr size_t MAX_TASK_NAME_LENGTH = 256;

enum class TaskState : uint8_t {
    Pending,
    Ready,
    Running,
    Completed,
    Failed,
    Cancelled,
    Retrying
};

enum class TaskPriority : uint8_t {
    Low = 0,
    Normal = 1,
    High = 2,
    Critical = 3
};

inline const char* task_state_str(TaskState s) {
    switch (s) {
        case TaskState::Pending:    return "Pending";
        case TaskState::Ready:      return "Ready";
        case TaskState::Running:    return "Running";
        case TaskState::Completed:  return "Completed";
        case TaskState::Failed:     return "Failed";
        case TaskState::Cancelled:  return "Cancelled";
        case TaskState::Retrying:   return "Retrying";
    }
    return "Unknown";
}

inline bool is_terminal_state(TaskState s) {
    return s == TaskState::Completed || s == TaskState::Failed || s == TaskState::Cancelled;
}

inline const char* task_priority_str(TaskPriority p) {
    switch (p) {
        case TaskPriority::Low:      return "Low";
        case TaskPriority::Normal:   return "Normal";
        case TaskPriority::High:     return "High";
        case TaskPriority::Critical: return "Critical";
    }
    return "Unknown";
}

class TitanError : public std::runtime_error {
public:
    explicit TitanError(const std::string& msg)
        : std::runtime_error(msg) {}
};

class CycleError : public TitanError {
public:
    explicit CycleError(const std::string& msg)
        : TitanError("Cycle detected: " + msg) {}

    const std::vector<TaskId>& cycle_nodes() const { return cycle_; }
    void set_cycle(std::vector<TaskId> c) { cycle_ = std::move(c); }

private:
    std::vector<TaskId> cycle_;
};

class TaskNotFoundError : public TitanError {
public:
    explicit TaskNotFoundError(TaskId id)
        : TitanError("Task not found: " + std::to_string(id)), id_(id) {}
    TaskId task_id() const { return id_; }

private:
    TaskId id_;
};

class DuplicateEdgeError : public TitanError {
public:
    DuplicateEdgeError(TaskId from, TaskId to)
        : TitanError("Duplicate edge: " + std::to_string(from) + " -> " + std::to_string(to)),
          from_(from), to_(to) {}
    TaskId from() const { return from_; }
    TaskId to() const { return to_; }

private:
    TaskId from_, to_;
};

class TaskFailedError : public TitanError {
public:
    TaskFailedError(TaskId id, const std::string& reason)
        : TitanError("Task " + std::to_string(id) + " failed: " + reason),
          id_(id) {}
    TaskId task_id() const { return id_; }

private:
    TaskId id_;
};

class TimeoutError : public TitanError {
public:
    TimeoutError(TaskId id, Duration elapsed)
        : TitanError("Task " + std::to_string(id) + " timed out after " +
                     std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()) + "ms"),
          id_(id), elapsed_(elapsed) {}
    TaskId task_id() const { return id_; }
    Duration elapsed() const { return elapsed_; }

private:
    TaskId id_;
    Duration elapsed_;
};

class IdGenerator {
public:
    IdGenerator() = default;
    IdGenerator(IdGenerator&& other) noexcept
        : counter_(other.counter_.load()) {}
    IdGenerator& operator=(IdGenerator&& other) noexcept {
        counter_.store(other.counter_.load());
        return *this;
    }
    IdGenerator(const IdGenerator&) = delete;
    IdGenerator& operator=(const IdGenerator&) = delete;

    TaskId next() { return ++counter_; }
    TaskId current() const { return counter_.load(); }

private:
    std::atomic<TaskId> counter_{0};
};

struct TaskConfig {
    std::string name;
    TaskPriority priority = TaskPriority::Normal;
    std::optional<Duration> timeout;
    int max_retries = 0;
    std::string resource_group;
};

} // namespace titanqueue
