#include "test_helpers.hpp"
#include <titanqueue/task_group.hpp>
#include <thread>
#include <chrono>
#include <atomic>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(TaskGroup, AddAndSize) {
    TaskGroup group("test");
    group.add(1);
    group.add(2);
    group.add(3);
    TITAN_ASSERT_EQ(group.size(), 3u);
    TITAN_ASSERT_EQ(group.name(), std::string("test"));
}

TITAN_TEST(TaskGroup, MarkCompleted) {
    TaskGroup group;
    group.add({1, 2, 3});
    group.mark_completed(1);
    group.mark_completed(2);
    TITAN_ASSERT_EQ(group.completed_count(), 2u);
    TITAN_ASSERT_EQ(group.pending_count(), 1u);
    TITAN_ASSERT_FALSE(group.all_done());

    group.mark_completed(3);
    TITAN_ASSERT_TRUE(group.all_done());
}

TITAN_TEST(TaskGroup, MarkFailed) {
    TaskGroup group;
    group.add({1, 2});
    group.mark_failed(1, "error msg");
    group.mark_completed(2);

    TITAN_ASSERT_TRUE(group.has_failures());
    TITAN_ASSERT_EQ(group.failed_count(), 1u);
    auto errs = group.errors();
    TITAN_ASSERT_EQ(errs[1], std::string("error msg"));
}

TITAN_TEST(TaskGroup, WaitAllDone) {
    TaskGroup group;
    group.add({1, 2});

    std::thread t([&] {
        std::this_thread::sleep_for(milliseconds(20));
        group.mark_completed(1);
        std::this_thread::sleep_for(milliseconds(20));
        group.mark_completed(2);
    });

    group.wait();
    TITAN_ASSERT_TRUE(group.all_done());
    t.join();
}

TITAN_TEST(TaskGroup, WaitForTimeout) {
    TaskGroup group;
    group.add(1);

    bool done = group.wait_for(milliseconds(20));
    TITAN_ASSERT_FALSE(done);
}

TITAN_TEST(TaskGroup, Cancel) {
    TaskGroup group;
    group.add({1, 2, 3});
    TITAN_ASSERT_FALSE(group.is_cancelled());
    group.cancel();
    TITAN_ASSERT_TRUE(group.is_cancelled());
}

TITAN_TEST(TaskGroup, OnAllDoneCallback) {
    TaskGroup group;
    group.add({1, 2});
    std::atomic<bool> fired{false};
    group.on_all_done([&] { fired = true; });

    group.mark_completed(1);
    TITAN_ASSERT_FALSE(fired.load());

    group.mark_completed(2);
    TITAN_ASSERT_TRUE(fired.load());
}

TITAN_TEST(TaskGroup, Reset) {
    TaskGroup group;
    group.add({1, 2});
    group.mark_completed(1);
    group.mark_failed(2, "err");

    group.reset();
    TITAN_ASSERT_EQ(group.completed_count(), 0u);
    TITAN_ASSERT_EQ(group.failed_count(), 0u);
    TITAN_ASSERT_FALSE(group.is_cancelled());
}

TITAN_TEST(TaskGroup, Remove) {
    TaskGroup group;
    group.add({1, 2, 3});
    group.remove(2);
    TITAN_ASSERT_EQ(group.size(), 2u);
}

TITAN_TEST(TaskGroup, CompletedAndFailedLists) {
    TaskGroup group;
    group.add({1, 2, 3, 4});
    group.mark_completed(1);
    group.mark_completed(3);
    group.mark_failed(2);
    group.mark_failed(4);

    TITAN_ASSERT_EQ(group.completed_tasks().size(), 2u);
    TITAN_ASSERT_EQ(group.failed_tasks().size(), 2u);
}

TITAN_TEST(TaskGroup, EmptyGroup) {
    TaskGroup group;
    TITAN_ASSERT_TRUE(group.all_done()); // empty is done
    TITAN_ASSERT_FALSE(group.has_failures());
    group.wait(); // should return immediately
}
