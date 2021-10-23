#include "test_helpers.hpp"
#include <titanqueue/priority_aging.hpp>
#include <thread>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(PriorityAging, InitialPriority) {
    PriorityAger ager;
    ager.register_task(1, TaskPriority::Low);
    TITAN_ASSERT_EQ(static_cast<int>(ager.effective_priority(1)),
                    static_cast<int>(TaskPriority::Low));
}

TITAN_TEST(PriorityAging, AgeBoostsPriority) {
    PriorityAger::AgingConfig cfg(milliseconds(20), 3);
    PriorityAger ager(cfg);

    ager.register_task(1, TaskPriority::Low);
    std::this_thread::sleep_for(milliseconds(25));

    size_t boosted = ager.age_all();
    TITAN_ASSERT_GE(boosted, 1u);
    TITAN_ASSERT_GT(static_cast<int>(ager.effective_priority(1)),
                    static_cast<int>(TaskPriority::Low));
}

TITAN_TEST(PriorityAging, MaxBoostCap) {
    PriorityAger::AgingConfig cfg(milliseconds(10), 2);
    PriorityAger ager(cfg);

    ager.register_task(1, TaskPriority::Low);
    std::this_thread::sleep_for(milliseconds(50));
    ager.age_all();

    // Low(0) + 2 boosts = High(2), not Critical(3)
    TITAN_ASSERT_LE(static_cast<int>(ager.effective_priority(1)),
                    static_cast<int>(TaskPriority::High));
}

TITAN_TEST(PriorityAging, CriticalNotBoosted) {
    PriorityAger::AgingConfig cfg(milliseconds(10), 3);
    PriorityAger ager(cfg);

    ager.register_task(1, TaskPriority::Critical);
    std::this_thread::sleep_for(milliseconds(30));
    ager.age_all();

    TITAN_ASSERT_EQ(static_cast<int>(ager.effective_priority(1)),
                    static_cast<int>(TaskPriority::Critical));
}

TITAN_TEST(PriorityAging, Remove) {
    PriorityAger ager;
    ager.register_task(1, TaskPriority::Normal);
    ager.register_task(2, TaskPriority::Low);
    TITAN_ASSERT_EQ(ager.tracked_count(), 2u);

    ager.remove(1);
    TITAN_ASSERT_EQ(ager.tracked_count(), 1u);
}

TITAN_TEST(PriorityAging, TotalBoosts) {
    PriorityAger::AgingConfig cfg(milliseconds(10), 3);
    PriorityAger ager(cfg);

    ager.register_task(1, TaskPriority::Low);
    ager.register_task(2, TaskPriority::Low);
    std::this_thread::sleep_for(milliseconds(25));
    ager.age_all();

    TITAN_ASSERT_GE(ager.total_boosts(), 2u);
}

TITAN_TEST(PriorityAging, Clear) {
    PriorityAger ager;
    ager.register_task(1, TaskPriority::Low);
    ager.clear();
    TITAN_ASSERT_EQ(ager.tracked_count(), 0u);
    TITAN_ASSERT_EQ(ager.total_boosts(), 0u);
}

TITAN_TEST(PriorityAging, NoBoostBeforeInterval) {
    PriorityAger::AgingConfig cfg(seconds(60), 3);
    PriorityAger ager(cfg);

    ager.register_task(1, TaskPriority::Low);
    size_t boosted = ager.age_all();
    TITAN_ASSERT_EQ(boosted, 0u);
}
