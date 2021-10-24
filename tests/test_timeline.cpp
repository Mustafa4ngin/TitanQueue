#include "test_helpers.hpp"
#include <titanqueue/timeline.hpp>
#include <thread>
#include <set>

using namespace titanqueue;

TITAN_TEST(Timeline, RecordAndRetrieve) {
    Timeline tl;
    tl.record(1, EventType::Enqueue, "task_a");
    tl.record(1, EventType::Start);
    tl.record(1, EventType::Complete, "success");

    TITAN_ASSERT_EQ(tl.size(), 3u);
    auto entries = tl.entries();
    TITAN_ASSERT_TRUE(entries[0].event == EventType::Enqueue);
    TITAN_ASSERT_TRUE(entries[1].event == EventType::Start);
    TITAN_ASSERT_TRUE(entries[2].event == EventType::Complete);
    TITAN_ASSERT_EQ(entries[0].metadata, "task_a");
}

TITAN_TEST(Timeline, EntriesForTask) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Enqueue);
    tl.record(1, EventType::Start);
    tl.record(2, EventType::Start);
    tl.record(1, EventType::Complete);
    tl.record(2, EventType::Fail, "error");

    auto t1_entries = tl.entries_for(1);
    TITAN_ASSERT_EQ(t1_entries.size(), 3u);
    TITAN_ASSERT_TRUE(t1_entries[2].event == EventType::Complete);

    auto t2_entries = tl.entries_for(2);
    TITAN_ASSERT_EQ(t2_entries.size(), 3u);
    TITAN_ASSERT_TRUE(t2_entries[2].event == EventType::Fail);
    TITAN_ASSERT_EQ(t2_entries[2].metadata, "error");
}

TITAN_TEST(Timeline, EntriesByType) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Enqueue);
    tl.record(3, EventType::Enqueue);
    tl.record(1, EventType::Start);
    tl.record(1, EventType::Fail);

    auto enqueues = tl.entries_by_type(EventType::Enqueue);
    TITAN_ASSERT_EQ(enqueues.size(), 3u);

    auto fails = tl.entries_by_type(EventType::Fail);
    TITAN_ASSERT_EQ(fails.size(), 1u);
    TITAN_ASSERT_EQ(fails[0].task_id, 1u);
}

TITAN_TEST(Timeline, FilterPredicate) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Enqueue);
    tl.record(3, EventType::Start);
    tl.record(4, EventType::Complete);
    tl.record(5, EventType::Fail, "err");

    // Filter for tasks with metadata
    auto with_meta = tl.filter([](const TimelineEntry& e) {
        return !e.metadata.empty();
    });
    TITAN_ASSERT_EQ(with_meta.size(), 1u);
    TITAN_ASSERT_EQ(with_meta[0].task_id, 5u);

    // Filter for task_id > 3
    auto high_ids = tl.filter([](const TimelineEntry& e) {
        return e.task_id > 3;
    });
    TITAN_ASSERT_EQ(high_ids.size(), 2u);
}

TITAN_TEST(Timeline, CountByType) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Enqueue);
    tl.record(1, EventType::Start);
    tl.record(1, EventType::Retry);
    tl.record(1, EventType::Start);
    tl.record(1, EventType::Complete);

    TITAN_ASSERT_EQ(tl.count_by_type(EventType::Enqueue), 2u);
    TITAN_ASSERT_EQ(tl.count_by_type(EventType::Start), 2u);
    TITAN_ASSERT_EQ(tl.count_by_type(EventType::Retry), 1u);
    TITAN_ASSERT_EQ(tl.count_by_type(EventType::Complete), 1u);
    TITAN_ASSERT_EQ(tl.count_by_type(EventType::Timeout), 0u);
}

TITAN_TEST(Timeline, TaskIds) {
    Timeline tl;
    tl.record(5, EventType::Enqueue);
    tl.record(3, EventType::Enqueue);
    tl.record(5, EventType::Start);
    tl.record(7, EventType::Enqueue);
    tl.record(3, EventType::Complete);

    auto ids = tl.task_ids();
    TITAN_ASSERT_EQ(ids.size(), 3u);
    std::set<TaskId> id_set(ids.begin(), ids.end());
    TITAN_ASSERT_TRUE(id_set.count(5) > 0);
    TITAN_ASSERT_TRUE(id_set.count(3) > 0);
    TITAN_ASSERT_TRUE(id_set.count(7) > 0);
}

TITAN_TEST(Timeline, ClearTimeline) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Start);
    TITAN_ASSERT_EQ(tl.size(), 2u);

    tl.clear();
    TITAN_ASSERT_EQ(tl.size(), 0u);
    TITAN_ASSERT_TRUE(tl.entries().empty());
}

TITAN_TEST(Timeline, ToStringOutput) {
    Timeline tl;
    tl.record(1, EventType::Enqueue, "job_alpha");
    tl.record(1, EventType::Start);
    tl.record(1, EventType::Complete);

    auto str = tl.to_string();
    TITAN_ASSERT(str.find("Timeline") != std::string::npos);
    TITAN_ASSERT(str.find("Enqueue") != std::string::npos);
    TITAN_ASSERT(str.find("Start") != std::string::npos);
    TITAN_ASSERT(str.find("Complete") != std::string::npos);
    TITAN_ASSERT(str.find("job_alpha") != std::string::npos);
}

TITAN_TEST(Timeline, TaskSummary) {
    Timeline tl;
    tl.record(10, EventType::Enqueue);
    tl.record(10, EventType::Start);
    tl.record(20, EventType::Enqueue);
    tl.record(10, EventType::Fail, "crash");

    auto summary = tl.task_summary(10);
    TITAN_ASSERT(summary.find("Task 10") != std::string::npos);
    TITAN_ASSERT(summary.find("Enqueue") != std::string::npos);
    TITAN_ASSERT(summary.find("Fail") != std::string::npos);
    TITAN_ASSERT(summary.find("crash") != std::string::npos);
}

TITAN_TEST(Timeline, SequenceOrdering) {
    Timeline tl;
    tl.record(1, EventType::Enqueue);
    tl.record(2, EventType::Enqueue);
    tl.record(3, EventType::Start);

    auto entries = tl.entries();
    TITAN_ASSERT_EQ(entries[0].sequence, 1u);
    TITAN_ASSERT_EQ(entries[1].sequence, 2u);
    TITAN_ASSERT_EQ(entries[2].sequence, 3u);
}

TITAN_TEST(Timeline, EventTypeStrings) {
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Enqueue)), "Enqueue");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Start)), "Start");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Complete)), "Complete");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Fail)), "Fail");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Cancel)), "Cancel");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Timeout)), "Timeout");
    TITAN_ASSERT_EQ(std::string(event_type_str(EventType::Retry)), "Retry");
}
