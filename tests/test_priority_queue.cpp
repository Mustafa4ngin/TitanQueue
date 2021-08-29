#include "test_helpers.hpp"
#include <titanqueue/priority_queue.hpp>
#include <set>

using namespace titanqueue;

TITAN_TEST(PriorityQueue, PushPop) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    pq.push(2, 5);
    pq.push(3, 20);
    auto [id, prio] = pq.pop();
    TITAN_ASSERT_EQ(id, 2u);
    TITAN_ASSERT_EQ(prio, 5);
}

TITAN_TEST(PriorityQueue, MinHeap) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 30);
    pq.push(2, 10);
    pq.push(3, 20);
    pq.push(4, 5);

    std::vector<int> order;
    while (!pq.empty()) {
        auto [id, p] = pq.pop();
        order.push_back(p);
    }
    std::vector<int> expected{5, 10, 20, 30};
    TITAN_ASSERT_EQ(order.size(), expected.size());
    for (size_t i = 0; i < order.size(); ++i) {
        TITAN_ASSERT_EQ(order[i], expected[i]);
    }
}

TITAN_TEST(PriorityQueue, MaxHeap) {
    IndexedPriorityQueue<int, std::greater<int>> pq;
    pq.push(1, 30);
    pq.push(2, 10);
    pq.push(3, 20);

    auto [id, p] = pq.pop();
    TITAN_ASSERT_EQ(p, 30);
}

TITAN_TEST(PriorityQueue, Update) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    pq.push(2, 20);
    pq.push(3, 30);

    pq.update(3, 5);
    auto [id, p] = pq.pop();
    TITAN_ASSERT_EQ(id, 3u);
    TITAN_ASSERT_EQ(p, 5);
}

TITAN_TEST(PriorityQueue, UpdateIncrease) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    pq.push(2, 20);

    pq.update(1, 30);
    auto [id, p] = pq.pop();
    TITAN_ASSERT_EQ(id, 2u);
    TITAN_ASSERT_EQ(p, 20);
}

TITAN_TEST(PriorityQueue, Remove) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    pq.push(2, 20);
    pq.push(3, 30);

    pq.remove(2);
    TITAN_ASSERT_EQ(pq.size(), 2u);
    TITAN_ASSERT_FALSE(pq.contains(2));
}

TITAN_TEST(PriorityQueue, Contains) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    TITAN_ASSERT_TRUE(pq.contains(1));
    TITAN_ASSERT_FALSE(pq.contains(2));
}

TITAN_TEST(PriorityQueue, PriorityOf) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 42);
    TITAN_ASSERT_EQ(pq.priority_of(1), 42);
}

TITAN_TEST(PriorityQueue, Peek) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 20);
    pq.push(2, 10);
    auto [id, p] = pq.peek();
    TITAN_ASSERT_EQ(id, 2u);
    TITAN_ASSERT_EQ(p, 10);
    TITAN_ASSERT_EQ(pq.size(), 2u);
}

TITAN_TEST(PriorityQueue, Clear) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    pq.push(2, 20);
    pq.clear();
    TITAN_ASSERT_TRUE(pq.empty());
    TITAN_ASSERT_EQ(pq.size(), 0u);
}

TITAN_TEST(PriorityQueue, EmptyPopThrows) {
    IndexedPriorityQueue<int> pq;
    TITAN_ASSERT_THROWS(pq.pop(), TitanError);
}

TITAN_TEST(PriorityQueue, TryPopEmpty) {
    IndexedPriorityQueue<int> pq;
    auto result = pq.try_pop();
    TITAN_ASSERT_FALSE(result.has_value());
}

TITAN_TEST(PriorityQueue, TryPopNonEmpty) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    auto result = pq.try_pop();
    TITAN_ASSERT_TRUE(result.has_value());
    TITAN_ASSERT_EQ(result->first, 1u);
}

TITAN_TEST(PriorityQueue, DuplicateKeyThrows) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    TITAN_ASSERT_THROWS(pq.push(1, 20), TitanError);
}

TITAN_TEST(PriorityQueue, UpdateNonexistentThrows) {
    IndexedPriorityQueue<int> pq;
    TITAN_ASSERT_THROWS(pq.update(99, 10), TaskNotFoundError);
}

TITAN_TEST(PriorityQueue, LargeQueue) {
    IndexedPriorityQueue<int> pq;
    for (int i = 100; i >= 1; --i) {
        pq.push(static_cast<TaskId>(i), i);
    }
    TITAN_ASSERT_EQ(pq.size(), 100u);
    int last = -1;
    while (!pq.empty()) {
        auto [id, p] = pq.pop();
        TITAN_ASSERT_GT(p, last);
        last = p;
    }
}

TITAN_TEST(PriorityQueue, DoubleType) {
    IndexedPriorityQueue<double> pq;
    pq.push(1, 3.14);
    pq.push(2, 2.71);
    pq.push(3, 1.41);
    auto [id, p] = pq.pop();
    TITAN_ASSERT_EQ(id, 3u);
    TITAN_ASSERT_NEAR(p, 1.41, 0.001);
}

TITAN_TEST(PriorityQueue, RemoveHead) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 5);
    pq.push(2, 10);
    pq.push(3, 15);
    pq.remove(1);
    auto [id, p] = pq.pop();
    TITAN_ASSERT_EQ(id, 2u);
}

TITAN_TEST(PriorityQueue, RemoveTail) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 5);
    pq.push(2, 10);
    pq.push(3, 15);
    pq.remove(3);
    TITAN_ASSERT_EQ(pq.size(), 2u);
}

TITAN_TEST(PriorityQueue, RemoveNonexistent) {
    IndexedPriorityQueue<int> pq;
    pq.push(1, 10);
    TITAN_ASSERT_NO_THROW(pq.remove(999));
}
