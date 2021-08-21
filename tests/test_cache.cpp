#include "test_helpers.hpp"
#include <titanqueue/cache.hpp>

using namespace titanqueue;

TITAN_TEST(Cache, PutAndGet) {
    ResultCache cache(10);
    cache.put(1, std::any(42));
    auto val = cache.get(1);
    TITAN_ASSERT_TRUE(val.has_value());
    TITAN_ASSERT_EQ(std::any_cast<int>(*val), 42);
}

TITAN_TEST(Cache, GetMiss) {
    ResultCache cache(10);
    auto val = cache.get(999);
    TITAN_ASSERT_FALSE(val.has_value());
}

TITAN_TEST(Cache, Has) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    TITAN_ASSERT_TRUE(cache.has(1));
    TITAN_ASSERT_FALSE(cache.has(2));
}

TITAN_TEST(Cache, Invalidate) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    cache.invalidate(1);
    TITAN_ASSERT_FALSE(cache.has(1));
}

TITAN_TEST(Cache, Clear) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.clear();
    TITAN_ASSERT_EQ(cache.size(), 0u);
}

TITAN_TEST(Cache, MaxSize) {
    ResultCache cache(3);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));
    cache.put(4, std::any(4));
    TITAN_ASSERT_EQ(cache.size(), 3u);
    TITAN_ASSERT_FALSE(cache.has(1)); // evicted (LRU/FIFO)
    TITAN_ASSERT_TRUE(cache.has(4));
}

TITAN_TEST(Cache, LRUEviction) {
    ResultCache cache(3, EvictionPolicy::LRU);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));
    cache.get(1); // touch 1, making 2 the LRU
    cache.put(4, std::any(4));
    TITAN_ASSERT_FALSE(cache.has(2)); // 2 was LRU
    TITAN_ASSERT_TRUE(cache.has(1));
    TITAN_ASSERT_TRUE(cache.has(3));
    TITAN_ASSERT_TRUE(cache.has(4));
}

TITAN_TEST(Cache, FIFOEviction) {
    ResultCache cache(3, EvictionPolicy::FIFO);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));
    cache.get(1); // touch doesn't matter for FIFO
    cache.put(4, std::any(4));
    TITAN_ASSERT_FALSE(cache.has(1)); // first in, first out
    TITAN_ASSERT_TRUE(cache.has(4));
}

TITAN_TEST(Cache, UpdateExisting) {
    ResultCache cache(10);
    cache.put(1, std::any(10));
    cache.put(1, std::any(20));
    TITAN_ASSERT_EQ(std::any_cast<int>(*cache.get(1)), 20);
    TITAN_ASSERT_EQ(cache.size(), 1u);
}

TITAN_TEST(Cache, Stats) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    cache.get(1);
    cache.get(2);
    auto s = cache.stats();
    TITAN_ASSERT_EQ(s.hits, 1u);
    TITAN_ASSERT_EQ(s.misses, 1u);
    TITAN_ASSERT_EQ(s.puts, 1u);
    TITAN_ASSERT_NEAR(s.hit_rate(), 0.5, 0.001);
}

TITAN_TEST(Cache, ResetStats) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    cache.get(1);
    cache.reset_stats();
    auto s = cache.stats();
    TITAN_ASSERT_EQ(s.hits, 0u);
    TITAN_ASSERT_EQ(s.misses, 0u);
}

TITAN_TEST(Cache, InvalidateNonexistent) {
    ResultCache cache(10);
    TITAN_ASSERT_NO_THROW(cache.invalidate(999));
}

TITAN_TEST(Cache, CascadeInvalidation) {
    ResultCache cache(10);
    cache.register_dependency(2, 1); // 2 depends on 1
    cache.register_dependency(3, 2); // 3 depends on 2
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));

    cache.invalidate_cascade(1);
    TITAN_ASSERT_FALSE(cache.has(1));
    TITAN_ASSERT_FALSE(cache.has(2));
    TITAN_ASSERT_FALSE(cache.has(3));
}

TITAN_TEST(Cache, CascadePartial) {
    ResultCache cache(10);
    cache.register_dependency(2, 1);
    cache.register_dependency(3, 1);
    cache.register_dependency(4, 2);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));
    cache.put(4, std::any(4));
    cache.put(5, std::any(5)); // independent

    cache.invalidate_cascade(1);
    TITAN_ASSERT_FALSE(cache.has(1));
    TITAN_ASSERT_FALSE(cache.has(2));
    TITAN_ASSERT_FALSE(cache.has(3));
    TITAN_ASSERT_FALSE(cache.has(4));
    TITAN_ASSERT_TRUE(cache.has(5));
}

TITAN_TEST(Cache, InvalidateWithDependents) {
    ResultCache cache(10);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));

    std::unordered_map<TaskId, std::vector<TaskId>> deps = {
        {1, {2, 3}}
    };
    cache.invalidate_with_dependents(1, deps);
    TITAN_ASSERT_EQ(cache.size(), 0u);
}

TITAN_TEST(Cache, EvictionStats) {
    ResultCache cache(2);
    cache.put(1, std::any(1));
    cache.put(2, std::any(2));
    cache.put(3, std::any(3));
    TITAN_ASSERT_EQ(cache.stats().evictions, 1u);
}

TITAN_TEST(Cache, StringValues) {
    ResultCache cache(10);
    cache.put(1, std::any(std::string("hello")));
    auto val = cache.get(1);
    TITAN_ASSERT_EQ(std::any_cast<std::string>(*val), std::string("hello"));
}

TITAN_TEST(Cache, MaxSizeAccessor) {
    ResultCache cache(42);
    TITAN_ASSERT_EQ(cache.max_size(), 42u);
}
