#include "test_helpers.hpp"
#include <titanqueue/deadlock_detector.hpp>

using namespace titanqueue;

TITAN_TEST(DeadlockDetector, NoDeadlock) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_acquire(2, "B");
    TITAN_ASSERT_FALSE(dd.has_deadlock());
}

TITAN_TEST(DeadlockDetector, SimpleDeadlock) {
    DeadlockDetector dd;
    // Thread 1 holds A, waits for B
    dd.record_acquire(1, "A");
    dd.record_wait(1, "B");
    // Thread 2 holds B, waits for A
    dd.record_acquire(2, "B");
    dd.record_wait(2, "A");

    TITAN_ASSERT_TRUE(dd.has_deadlock());
    auto cycle = dd.detect_cycle();
    TITAN_ASSERT_GE(cycle.size(), 2u);
}

TITAN_TEST(DeadlockDetector, ThreeWayDeadlock) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_wait(1, "B");
    dd.record_acquire(2, "B");
    dd.record_wait(2, "C");
    dd.record_acquire(3, "C");
    dd.record_wait(3, "A");

    TITAN_ASSERT_TRUE(dd.has_deadlock());
}

TITAN_TEST(DeadlockDetector, HeldBy) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_acquire(1, "B");
    auto held = dd.held_by(1);
    TITAN_ASSERT_EQ(held.size(), 2u);
}

TITAN_TEST(DeadlockDetector, HolderOf) {
    DeadlockDetector dd;
    dd.record_acquire(42, "mutex_x");
    TITAN_ASSERT_EQ(dd.holder_of("mutex_x"), 42u);
    TITAN_ASSERT_EQ(dd.holder_of("unknown"), 0u);
}

TITAN_TEST(DeadlockDetector, WaitingFor) {
    DeadlockDetector dd;
    dd.record_wait(1, "resource_A");
    TITAN_ASSERT_EQ(dd.waiting_for(1), std::string("resource_A"));
    TITAN_ASSERT_EQ(dd.waiting_for(2), std::string(""));
}

TITAN_TEST(DeadlockDetector, ClearWait) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_wait(1, "B");
    dd.record_acquire(2, "B");
    dd.record_wait(2, "A");

    TITAN_ASSERT_TRUE(dd.has_deadlock());

    dd.clear_wait(1);
    TITAN_ASSERT_FALSE(dd.has_deadlock());
}

TITAN_TEST(DeadlockDetector, Release) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    TITAN_ASSERT_EQ(dd.holder_of("A"), 1u);

    dd.record_release(1, "A");
    TITAN_ASSERT_EQ(dd.holder_of("A"), 0u);
}

TITAN_TEST(DeadlockDetector, Clear) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_acquire(2, "B");
    dd.clear();
    TITAN_ASSERT_EQ(dd.thread_count(), 0u);
    TITAN_ASSERT_EQ(dd.resource_count(), 0u);
}

TITAN_TEST(DeadlockDetector, Counts) {
    DeadlockDetector dd;
    dd.record_acquire(1, "A");
    dd.record_acquire(2, "B");
    dd.record_wait(3, "A");
    TITAN_ASSERT_EQ(dd.thread_count(), 3u);
    TITAN_ASSERT_EQ(dd.resource_count(), 2u);
}

TITAN_TEST(DeadlockDetector, Guard) {
    DeadlockDetector dd;
    {
        DetectedResourceGuard guard(dd, "my_mutex");
        auto tid = DeadlockDetector::current_thread_id();
        TITAN_ASSERT_EQ(dd.holder_of("my_mutex"), tid);
    }
    TITAN_ASSERT_EQ(dd.holder_of("my_mutex"), 0u);
}

TITAN_TEST(DeadlockDetector, CurrentThreadId) {
    auto id = DeadlockDetector::current_thread_id();
    TITAN_ASSERT_NE(id, 0u);
}
