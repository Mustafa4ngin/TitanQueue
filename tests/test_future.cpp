#include "test_helpers.hpp"
#include <titanqueue/future.hpp>
#include <thread>

using namespace titanqueue;

TITAN_TEST(Future, BasicFulfill) {
    TitanPromise<int> p;
    auto f = p.get_future();
    TITAN_ASSERT_FALSE(f.is_ready());
    p.set_value(42);
    TITAN_ASSERT_TRUE(f.is_ready());
    TITAN_ASSERT_EQ(f.get(), 42);
}

TITAN_TEST(Future, BasicReject) {
    TitanPromise<int> p;
    auto f = p.get_future();
    p.set_error("fail");
    TITAN_ASSERT_TRUE(f.is_ready());
    TITAN_ASSERT_THROWS(f.get(), TitanError);
}

TITAN_TEST(Future, WaitBlocks) {
    TitanPromise<int> p;
    auto f = p.get_future();
    std::thread t([&p]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        p.set_value(99);
    });
    f.wait();
    TITAN_ASSERT_EQ(f.get(), 99);
    t.join();
}

TITAN_TEST(Future, WaitForTimeout) {
    TitanPromise<int> p;
    auto f = p.get_future();
    bool ready = f.wait_for(std::chrono::milliseconds(5));
    TITAN_ASSERT_FALSE(ready);
    p.set_value(1);
    ready = f.wait_for(std::chrono::milliseconds(5));
    TITAN_ASSERT_TRUE(ready);
}

TITAN_TEST(Future, TryGet) {
    TitanPromise<int> p;
    auto f = p.get_future();
    auto val = f.try_get();
    TITAN_ASSERT_FALSE(val.has_value());
    p.set_value(7);
    val = f.try_get();
    TITAN_ASSERT_TRUE(val.has_value());
    TITAN_ASSERT_EQ(*val, 7);
}

TITAN_TEST(Future, ThenChain) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .then([](int x) { return x * 2; })
        .then([](int x) { return x + 1; });
    p.set_value(5);
    TITAN_ASSERT_EQ(f.get(), 11);
}

TITAN_TEST(Future, ThenPropagatesError) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .then([](int x) { return x * 2; });
    p.set_error("upstream failed");
    TITAN_ASSERT_THROWS(f.get(), TitanError);
}

TITAN_TEST(Future, ThenExceptionBecomesError) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .then([](int) -> int { throw std::runtime_error("boom"); });
    p.set_value(1);
    TITAN_ASSERT_THROWS(f.get(), TitanError);
}

TITAN_TEST(Future, OnErrorRecovers) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .on_error([](const std::string&) { return -1; });
    p.set_error("fail");
    TITAN_ASSERT_EQ(f.get(), -1);
}

TITAN_TEST(Future, OnErrorPassthroughOnSuccess) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .on_error([](const std::string&) { return -1; });
    p.set_value(42);
    TITAN_ASSERT_EQ(f.get(), 42);
}

TITAN_TEST(Future, VoidFuture) {
    TitanPromise<void> p;
    auto f = p.get_future();
    bool called = false;
    auto f2 = f.then([&called]() { called = true; return 10; });
    p.set_value();
    TITAN_ASSERT_EQ(f2.get(), 10);
    TITAN_ASSERT_TRUE(called);
}

TITAN_TEST(Future, VoidFutureError) {
    TitanPromise<void> p;
    auto f = p.get_future();
    p.set_error("void fail");
    TITAN_ASSERT_THROWS(f.get(), TitanError);
}

TITAN_TEST(Future, WhenAllSuccess) {
    std::vector<TitanPromise<int>> promises(3);
    std::vector<TitanFuture<int>> futures;
    for (auto& p : promises) futures.push_back(p.get_future());
    auto all = when_all(futures);
    promises[0].set_value(1);
    promises[1].set_value(2);
    promises[2].set_value(3);
    auto result = all.get();
    TITAN_ASSERT_EQ(result.size(), 3u);
    TITAN_ASSERT_EQ(result[0], 1);
    TITAN_ASSERT_EQ(result[1], 2);
    TITAN_ASSERT_EQ(result[2], 3);
}

TITAN_TEST(Future, WhenAllError) {
    std::vector<TitanPromise<int>> promises(3);
    std::vector<TitanFuture<int>> futures;
    for (auto& p : promises) futures.push_back(p.get_future());
    auto all = when_all(futures);
    promises[0].set_value(1);
    promises[1].set_error("bad");
    promises[2].set_value(3);
    TITAN_ASSERT_THROWS(all.get(), TitanError);
}

TITAN_TEST(Future, WhenAllEmpty) {
    std::vector<TitanFuture<int>> futures;
    auto all = when_all(futures);
    auto result = all.get();
    TITAN_ASSERT_EQ(result.size(), 0u);
}

TITAN_TEST(Future, WhenAnyFirst) {
    std::vector<TitanPromise<int>> promises(3);
    std::vector<TitanFuture<int>> futures;
    for (auto& p : promises) futures.push_back(p.get_future());
    auto any = when_any(futures);
    promises[1].set_value(42);
    TITAN_ASSERT_EQ(any.get(), 42);
}

TITAN_TEST(Future, WhenAnyError) {
    std::vector<TitanPromise<int>> promises(2);
    std::vector<TitanFuture<int>> futures;
    for (auto& p : promises) futures.push_back(p.get_future());
    auto any = when_any(futures);
    promises[0].set_error("err");
    TITAN_ASSERT_THROWS(any.get(), TitanError);
}

TITAN_TEST(Future, WhenAnyEmpty) {
    std::vector<TitanFuture<int>> futures;
    auto any = when_any(futures);
    TITAN_ASSERT_THROWS(any.get(), TitanError);
}

TITAN_TEST(Future, FutureState) {
    TitanPromise<int> p;
    auto f = p.get_future();
    TITAN_ASSERT_EQ(static_cast<int>(f.state()), static_cast<int>(FutureState::Pending));
    p.set_value(1);
    TITAN_ASSERT_EQ(static_cast<int>(f.state()), static_cast<int>(FutureState::Fulfilled));
}

TITAN_TEST(Future, DoubleSetThrows) {
    TitanPromise<int> p;
    p.set_value(1);
    TITAN_ASSERT_THROWS(p.set_value(2), TitanError);
}

TITAN_TEST(Future, CallbackAfterResolve) {
    TitanPromise<int> p;
    auto f = p.get_future();
    p.set_value(10);
    auto f2 = f.then([](int x) { return x + 5; });
    TITAN_ASSERT_EQ(f2.get(), 15);
}

TITAN_TEST(Future, StringFuture) {
    TitanPromise<std::string> p;
    auto f = p.get_future()
        .then([](const std::string& s) { return s.size(); });
    p.set_value("hello world");
    TITAN_ASSERT_EQ(f.get(), 11u);
}

TITAN_TEST(Future, MultipleThenChain) {
    TitanPromise<int> p;
    auto f = p.get_future()
        .then([](int x) { return x + 1; })
        .then([](int x) { return x * 3; })
        .then([](int x) { return std::to_string(x); });
    p.set_value(2);
    TITAN_ASSERT_EQ(f.get(), std::string("9"));
}

TITAN_TEST(Future, ConcurrentResolve) {
    constexpr int N = 50;
    std::vector<TitanPromise<int>> promises(N);
    std::vector<TitanFuture<int>> futures;
    for (auto& p : promises) futures.push_back(p.get_future());

    std::vector<std::thread> threads;
    for (int i = 0; i < N; ++i) {
        threads.emplace_back([&promises, i]() {
            std::this_thread::sleep_for(std::chrono::microseconds(i * 10));
            promises[i].set_value(i * i);
        });
    }

    for (int i = 0; i < N; ++i) {
        TITAN_ASSERT_EQ(futures[i].get(), i * i);
    }

    for (auto& t : threads) t.join();
}
