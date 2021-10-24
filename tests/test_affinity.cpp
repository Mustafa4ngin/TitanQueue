#include "test_helpers.hpp"
#include <titanqueue/affinity.hpp>
#include <set>
#include <unordered_set>

using namespace titanqueue;

TITAN_TEST(Affinity, WorkerAffinityMapRecordAndQuery) {
    WorkerAffinityMap map;
    map.record_execution(1, 0);
    map.record_execution(2, 1);
    map.record_execution(3, 2);

    TITAN_ASSERT_EQ(map.preferred_worker(1), 0);
    TITAN_ASSERT_EQ(map.preferred_worker(2), 1);
    TITAN_ASSERT_EQ(map.preferred_worker(3), 2);
    TITAN_ASSERT_EQ(map.preferred_worker(99), -1); // no preference
    TITAN_ASSERT_EQ(map.size(), 3u);
}

TITAN_TEST(Affinity, WorkerAffinityMapHasPreference) {
    WorkerAffinityMap map;
    TITAN_ASSERT_FALSE(map.has_preference(1));
    map.record_execution(1, 3);
    TITAN_ASSERT_TRUE(map.has_preference(1));
    map.remove(1);
    TITAN_ASSERT_FALSE(map.has_preference(1));
}

TITAN_TEST(Affinity, WorkerAffinityMapClearAndTasks) {
    WorkerAffinityMap map;
    map.record_execution(10, 0);
    map.record_execution(20, 1);
    map.record_execution(30, 2);

    auto tasks = map.tasks();
    TITAN_ASSERT_EQ(tasks.size(), 3u);

    map.clear();
    TITAN_ASSERT_EQ(map.size(), 0u);
    TITAN_ASSERT_FALSE(map.has_preference(10));
}

TITAN_TEST(Affinity, WorkerAffinityMapOverwrite) {
    WorkerAffinityMap map;
    map.record_execution(1, 0);
    TITAN_ASSERT_EQ(map.worker_for(1), 0u);

    map.record_execution(1, 3);
    TITAN_ASSERT_EQ(map.worker_for(1), 3u);
    TITAN_ASSERT_EQ(map.size(), 1u); // still just one entry
}

TITAN_TEST(Affinity, StickyStrategy) {
    AffinityPolicy policy(AffinityStrategy::Sticky, 4);

    // First assignment: no preference, falls back to round-robin
    size_t w1 = policy.select_worker(1, 4);
    TITAN_ASSERT_LT(w1, 4u);

    // Record execution and verify stickiness
    policy.record_execution(1, 2);
    size_t w2 = policy.select_worker(1, 4);
    TITAN_ASSERT_EQ(w2, 2u);

    auto st = policy.stats();
    TITAN_ASSERT_GT(st.total_assignments, 0u);
    TITAN_ASSERT_EQ(st.sticky_hits, 1u);
    TITAN_ASSERT_EQ(st.sticky_misses, 1u);
}

TITAN_TEST(Affinity, RoundRobinStrategy) {
    AffinityPolicy policy(AffinityStrategy::RoundRobin, 4);

    std::vector<size_t> assignments;
    for (int i = 0; i < 8; ++i) {
        assignments.push_back(policy.select_worker(static_cast<TaskId>(i + 1), 4));
    }

    // Round-robin should cycle through workers
    for (int i = 0; i < 8; ++i) {
        TITAN_ASSERT_EQ(assignments[i], static_cast<size_t>(i % 4));
    }
}

TITAN_TEST(Affinity, RandomStrategy) {
    AffinityPolicy policy(AffinityStrategy::Random, 8);

    std::set<size_t> seen_workers;
    for (int i = 0; i < 100; ++i) {
        size_t w = policy.select_worker(static_cast<TaskId>(i + 1), 8);
        TITAN_ASSERT_LT(w, 8u);
        seen_workers.insert(w);
    }

    // With 100 assignments to 8 workers, we should see multiple workers used
    TITAN_ASSERT_GT(seen_workers.size(), 1u);
}

TITAN_TEST(Affinity, LeastLoadedStrategy) {
    AffinityPolicy policy(AffinityStrategy::LeastLoaded, 4);

    std::vector<WorkerLoad> loads = {
        {0, 10, 50},
        {1, 2,  30},
        {2, 8,  40},
        {3, 5,  20}
    };

    // Worker 1 has the least pending tasks (2)
    size_t w = policy.select_worker(1, 4, loads);
    TITAN_ASSERT_EQ(w, 1u);

    // Change loads so worker 3 is now least loaded
    loads[1].pending_tasks = 100;
    loads[3].pending_tasks = 1;
    w = policy.select_worker(2, 4, loads);
    TITAN_ASSERT_EQ(w, 3u);
}

TITAN_TEST(Affinity, LeastLoadedFallsBackToRoundRobin) {
    AffinityPolicy policy(AffinityStrategy::LeastLoaded, 4);

    // Empty worker_loads -> falls back to round-robin
    size_t w1 = policy.select_worker(1, 4);
    size_t w2 = policy.select_worker(2, 4);
    TITAN_ASSERT_LT(w1, 4u);
    TITAN_ASSERT_LT(w2, 4u);
    TITAN_ASSERT_NE(w1, w2); // round-robin gives different workers
}

TITAN_TEST(Affinity, StrategyChangeAndStats) {
    AffinityPolicy policy(AffinityStrategy::RoundRobin, 4);
    TITAN_ASSERT_EQ(std::string(affinity_strategy_str(policy.strategy())), "RoundRobin");

    policy.select_worker(1, 4);
    policy.select_worker(2, 4);
    auto st = policy.stats();
    TITAN_ASSERT_EQ(st.total_assignments, 2u);

    policy.set_strategy(AffinityStrategy::Sticky);
    TITAN_ASSERT_EQ(std::string(affinity_strategy_str(policy.strategy())), "Sticky");

    policy.reset_stats();
    st = policy.stats();
    TITAN_ASSERT_EQ(st.total_assignments, 0u);
}

TITAN_TEST(Affinity, WorkerForThrowsOnMissing) {
    WorkerAffinityMap map;
    bool threw = false;
    try {
        map.worker_for(999);
    } catch (const TitanError&) {
        threw = true;
    }
    TITAN_ASSERT_TRUE(threw);
}
