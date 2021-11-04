#pragma once
#include "common.hpp"
#include <vector>
#include <mutex>
#include <string>
#include <sstream>
#include <functional>
#include <chrono>
#include <iomanip>
#include <algorithm>

namespace titanqueue {

/// Types of events that can be recorded in the timeline.
enum class EventType : uint8_t {
    Enqueue,
    Start,
    Complete,
    Fail,
    Cancel,
    Timeout,
    Retry
};

inline const char* event_type_str(EventType e) {
    switch (e) {
        case EventType::Enqueue:  return "Enqueue";
        case EventType::Start:    return "Start";
        case EventType::Complete: return "Complete";
        case EventType::Fail:     return "Fail";
        case EventType::Cancel:   return "Cancel";
        case EventType::Timeout:  return "Timeout";
        case EventType::Retry:    return "Retry";
    }
    return "Unknown";
}

/// A single entry in the event timeline.
struct TimelineEntry {
    TaskId task_id;
    EventType event;
    TimePoint timestamp;
    std::string metadata;
    uint64_t sequence = 0; // global ordering

    /// Elapsed time since a reference point in milliseconds.
    double elapsed_ms(TimePoint reference) const {
        return std::chrono::duration<double, std::milli>(timestamp - reference).count();
    }
};

/// Ordered event log for debugging and analysis.
/// Records task lifecycle events in chronological order.
class Timeline {
public:
    static constexpr size_t kDefaultCapacity = 100000;

    explicit Timeline(size_t capacity = kDefaultCapacity);

    /// Record an event.
    void record(TaskId task_id, EventType event,
                const std::string& metadata = "");

    /// Record with explicit timestamp.
    void record_at(TaskId task_id, EventType event, TimePoint when,
                   const std::string& metadata = "");

    /// Get all entries.
    std::vector<TimelineEntry> entries() const;

    /// Get entries for a specific task.
    std::vector<TimelineEntry> entries_for(TaskId task_id) const;

    /// Get entries of a specific event type.
    std::vector<TimelineEntry> entries_by_type(EventType event) const;

    /// Query entries in a time range (inclusive).
    std::vector<TimelineEntry> entries_in_range(TimePoint start, TimePoint end) const;

    /// Filter entries with a predicate.
    std::vector<TimelineEntry> filter(
        std::function<bool(const TimelineEntry&)> predicate) const;

    /// Number of recorded entries.
    size_t size() const;

    /// Clear all entries.
    void clear();

    /// Get the first event timestamp (or now if empty).
    TimePoint start_time() const;

    /// Get the last event timestamp (or now if empty).
    TimePoint end_time() const;

    /// Total timeline duration.
    Duration duration() const;

    /// Human-readable summary of all events.
    std::string to_string() const;

    /// Summary for a specific task.
    std::string task_summary(TaskId task_id) const;

    /// Count events by type.
    size_t count_by_type(EventType event) const;

    /// Get unique task IDs in the timeline.
    std::vector<TaskId> task_ids() const;

private:
    mutable std::mutex mtx_;
    std::vector<TimelineEntry> entries_;
    TimePoint start_time_;
    uint64_t sequence_{0};
    bool has_entries_{false};
    size_t capacity_;
    uint64_t evicted_{0};
};

} // namespace titanqueue
