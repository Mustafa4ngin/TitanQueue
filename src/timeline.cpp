#include <titanqueue/timeline.hpp>
#include <unordered_set>

namespace titanqueue {

Timeline::Timeline(size_t capacity) : start_time_(Clock::now()), capacity_(capacity) {
    entries_.reserve(std::min(capacity, size_t(4096)));
}

void Timeline::record(TaskId task_id, EventType event,
                      const std::string& metadata) {
    record_at(task_id, event, Clock::now(), metadata);
}

void Timeline::record_at(TaskId task_id, EventType event, TimePoint when,
                          const std::string& metadata) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!has_entries_) {
        start_time_ = when;
        has_entries_ = true;
    }
    // Bounded capacity: evict oldest entries when full
    if (entries_.size() >= capacity_) {
        size_t evict_count = capacity_ / 10; // evict 10% in batch
        if (evict_count < 1) evict_count = 1;
        entries_.erase(entries_.begin(), entries_.begin() + evict_count);
        evicted_ += evict_count;
    }
    entries_.push_back({task_id, event, when, metadata, ++sequence_});
}

std::vector<TimelineEntry> Timeline::entries() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_;
}

std::vector<TimelineEntry> Timeline::entries_for(TaskId task_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TimelineEntry> result;
    for (auto& e : entries_) {
        if (e.task_id == task_id) result.push_back(e);
    }
    return result;
}

std::vector<TimelineEntry> Timeline::entries_by_type(EventType event) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TimelineEntry> result;
    for (auto& e : entries_) {
        if (e.event == event) result.push_back(e);
    }
    return result;
}

std::vector<TimelineEntry> Timeline::entries_in_range(TimePoint start,
                                                       TimePoint end) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TimelineEntry> result;
    for (auto& e : entries_) {
        if (e.timestamp >= start && e.timestamp <= end) {
            result.push_back(e);
        }
    }
    return result;
}

std::vector<TimelineEntry> Timeline::filter(
    std::function<bool(const TimelineEntry&)> predicate) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<TimelineEntry> result;
    for (auto& e : entries_) {
        if (predicate(e)) result.push_back(e);
    }
    return result;
}

size_t Timeline::size() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_.size();
}

void Timeline::clear() {
    std::lock_guard<std::mutex> lock(mtx_);
    entries_.clear();
    sequence_ = 0;
    has_entries_ = false;
}

TimePoint Timeline::start_time() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (entries_.empty()) return Clock::now();
    return entries_.front().timestamp;
}

TimePoint Timeline::end_time() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (entries_.empty()) return Clock::now();
    return entries_.back().timestamp;
}

Duration Timeline::duration() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (entries_.size() < 2) return Duration::zero();
    return entries_.back().timestamp - entries_.front().timestamp;
}

std::string Timeline::to_string() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream ss;
    ss << "Timeline (" << entries_.size() << " events):\n";

    TimePoint ref = has_entries_ ? start_time_ : Clock::now();
    for (auto& e : entries_) {
        double ms = std::chrono::duration<double, std::milli>(
            e.timestamp - ref).count();
        ss << "  [" << std::fixed << std::setprecision(3) << ms << "ms] "
           << "task=" << e.task_id << " "
           << event_type_str(e.event);
        if (!e.metadata.empty()) {
            ss << " (" << e.metadata << ")";
        }
        ss << "\n";
    }
    return ss.str();
}

std::string Timeline::task_summary(TaskId task_id) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream ss;
    ss << "Task " << task_id << " events:\n";

    TimePoint ref = has_entries_ ? start_time_ : Clock::now();
    for (auto& e : entries_) {
        if (e.task_id != task_id) continue;
        double ms = std::chrono::duration<double, std::milli>(
            e.timestamp - ref).count();
        ss << "  [" << std::fixed << std::setprecision(3) << ms << "ms] "
           << event_type_str(e.event);
        if (!e.metadata.empty()) {
            ss << " (" << e.metadata << ")";
        }
        ss << "\n";
    }
    return ss.str();
}

size_t Timeline::count_by_type(EventType event) const {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t count = 0;
    for (auto& e : entries_) {
        if (e.event == event) ++count;
    }
    return count;
}

std::vector<TaskId> Timeline::task_ids() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::unordered_set<TaskId> seen;
    std::vector<TaskId> result;
    for (auto& e : entries_) {
        if (seen.insert(e.task_id).second) {
            result.push_back(e.task_id);
        }
    }
    return result;
}

} // namespace titanqueue
