#include "test_helpers.hpp"
#include <titanqueue/retry_budget.hpp>
#include <chrono>
#include <thread>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(RetryBudget, AllowWithinBudget) {
    RetryBudget budget(10, seconds(60), 0);
    for (int i = 0; i < 10; ++i) {
        TITAN_ASSERT_TRUE(budget.can_retry());
    }
}

TITAN_TEST(RetryBudget, DenyOverBudget) {
    RetryBudget budget(3, seconds(60), 0);
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_FALSE(budget.can_retry()); // over budget
}

TITAN_TEST(RetryBudget, WindowExpiry) {
    RetryBudget budget(2, milliseconds(50), 0);
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_FALSE(budget.can_retry());

    std::this_thread::sleep_for(milliseconds(60));
    TITAN_ASSERT_TRUE(budget.can_retry()); // window expired
}

TITAN_TEST(RetryBudget, MinPerSecond) {
    RetryBudget budget(1, seconds(60), 5); // 1 budget but 5/sec floor
    TITAN_ASSERT_TRUE(budget.can_retry());
    TITAN_ASSERT_TRUE(budget.can_retry()); // floor allows extra
}

TITAN_TEST(RetryBudget, RecordSuccess) {
    RetryBudget budget(5, seconds(60));
    budget.record_success();
    budget.record_success();
    budget.can_retry();
    TITAN_ASSERT_LT(budget.retry_ratio(), 1.0);
}

TITAN_TEST(RetryBudget, Remaining) {
    RetryBudget budget(5, seconds(60), 0);
    TITAN_ASSERT_EQ(budget.remaining(), 5u);
    budget.can_retry();
    TITAN_ASSERT_EQ(budget.remaining(), 4u);
}

TITAN_TEST(RetryBudget, Stats) {
    RetryBudget budget(2, seconds(60), 0);
    budget.can_retry();
    budget.can_retry();
    budget.can_retry(); // denied
    budget.record_success();

    auto s = budget.stats();
    TITAN_ASSERT_EQ(s.total_allowed, 2u);
    TITAN_ASSERT_EQ(s.total_denied, 1u);
    TITAN_ASSERT_EQ(s.total_successes, 1u);
}

TITAN_TEST(RetryBudget, Reset) {
    RetryBudget budget(3, seconds(60), 0);
    budget.can_retry();
    budget.can_retry();
    budget.can_retry();
    TITAN_ASSERT_FALSE(budget.can_retry());

    budget.reset();
    TITAN_ASSERT_TRUE(budget.can_retry());
}

TITAN_TEST(RetryBudget, MaxRetries) {
    RetryBudget budget(10, seconds(30));
    TITAN_ASSERT_EQ(budget.max_retries(), 10u);
}
