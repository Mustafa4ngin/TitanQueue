#pragma once
#include "common.hpp"
#include <functional>
#include <vector>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <string>

namespace titanqueue {

/// Event types for lifecycle hooks.
enum class HookEvent : uint8_t {
    BeforeExecute,   // Before task work function runs
    AfterExecute,    // After task completes successfully
    OnFailure,       // When task throws an exception
    OnTimeout,       // When task times out
    OnCancel,        // When task is cancelled
    OnRetry,         // When task is retried
    OnDispatch,      // When task is dispatched to the pool
    OnComplete       // When all tasks finish (scheduler level)
};

inline const char* hook_event_str(HookEvent e) {
    switch (e) {
        case HookEvent::BeforeExecute: return "BeforeExecute";
        case HookEvent::AfterExecute:  return "AfterExecute";
        case HookEvent::OnFailure:     return "OnFailure";
        case HookEvent::OnTimeout:     return "OnTimeout";
        case HookEvent::OnCancel:      return "OnCancel";
        case HookEvent::OnRetry:       return "OnRetry";
        case HookEvent::OnDispatch:    return "OnDispatch";
        case HookEvent::OnComplete:    return "OnComplete";
    }
    return "Unknown";
}

struct HookContext {
    TaskId task_id = INVALID_TASK_ID;
    std::string task_name;
    TaskState state = TaskState::Pending;
    std::string error_message;
    Duration elapsed = Duration::zero();
    int retry_count = 0;
};

using HookCallback = std::function<void(const HookContext&)>;

/// Manages lifecycle hooks for task execution.
/// Multiple callbacks can be registered per event type.
class HookRegistry {
public:
    HookRegistry() = default;

    /// Register a callback for an event. Returns a registration ID.
    uint64_t on(HookEvent event, HookCallback callback);

    /// Register a callback for all events.
    uint64_t on_any(HookCallback callback);

    /// Remove a specific callback by ID.
    void remove(uint64_t id);

    /// Remove all callbacks for an event.
    void clear(HookEvent event);

    /// Remove all callbacks.
    void clear_all();

    /// Fire callbacks for an event with the given context.
    void fire(HookEvent event, const HookContext& ctx) const;

    /// Number of registered callbacks for an event.
    size_t count(HookEvent event) const;

    /// Total number of registered callbacks.
    size_t total_count() const;

private:
    struct Entry {
        uint64_t id;
        HookEvent event;
        HookCallback callback;
        bool any_event = false;
    };

    mutable std::mutex mtx_;
    // COW: fire() snapshots the shared_ptr; mutations copy-on-write
    std::shared_ptr<std::vector<Entry>> entries_ = std::make_shared<std::vector<Entry>>();
    uint64_t next_id_ = 1;

    void cow_();
};

} // namespace titanqueue
