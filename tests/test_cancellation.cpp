#include "test_helpers.hpp"
#include <titanqueue/cancellation.hpp>
#include <thread>
#include <atomic>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Cancellation, BasicCancel) {
    CancellationSource src;
    auto token = src.token();

    TITAN_ASSERT_FALSE(token.is_cancelled());
    TITAN_ASSERT_FALSE(src.is_cancelled());

    src.cancel();

    TITAN_ASSERT_TRUE(token.is_cancelled());
    TITAN_ASSERT_TRUE(src.is_cancelled());
}

TITAN_TEST(Cancellation, MultipleTokens) {
    CancellationSource src;
    auto t1 = src.token();
    auto t2 = src.token();
    auto t3 = src.token();

    src.cancel();

    TITAN_ASSERT_TRUE(t1.is_cancelled());
    TITAN_ASSERT_TRUE(t2.is_cancelled());
    TITAN_ASSERT_TRUE(t3.is_cancelled());
}

TITAN_TEST(Cancellation, Callback) {
    CancellationSource src;
    std::atomic<int> count{0};

    src.on_cancel([&] { count++; });
    src.on_cancel([&] { count++; });

    TITAN_ASSERT_EQ(count.load(), 0);
    src.cancel();
    TITAN_ASSERT_EQ(count.load(), 2);
}

TITAN_TEST(Cancellation, CallbackFromToken) {
    CancellationSource src;
    auto token = src.token();
    std::atomic<bool> fired{false};

    token.on_cancel([&] { fired = true; });
    src.cancel();
    TITAN_ASSERT_TRUE(fired.load());
}

TITAN_TEST(Cancellation, RemoveCallback) {
    CancellationSource src;
    std::atomic<int> count{0};

    auto id = src.on_cancel([&] { count++; });
    src.remove_callback(id);
    src.cancel();

    TITAN_ASSERT_EQ(count.load(), 0);
}

TITAN_TEST(Cancellation, ThrowIfCancelled) {
    CancellationSource src;
    auto token = src.token();

    TITAN_ASSERT_NO_THROW(token.throw_if_cancelled());

    src.cancel();
    TITAN_ASSERT_THROWS(token.throw_if_cancelled(), TitanError);
}

TITAN_TEST(Cancellation, NoneToken) {
    auto token = CancellationToken::none();
    TITAN_ASSERT_FALSE(token.is_cancelled());
    TITAN_ASSERT_NO_THROW(token.throw_if_cancelled());
}

TITAN_TEST(Cancellation, ConcurrentCancel) {
    CancellationSource src;
    auto token = src.token();
    std::atomic<int> callback_count{0};

    for (int i = 0; i < 10; ++i) {
        src.on_cancel([&] { callback_count++; });
    }

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] { src.cancel(); });
    }
    for (auto& t : threads) t.join();

    // Callbacks should fire exactly once (first cancel wins)
    TITAN_ASSERT_EQ(callback_count.load(), 10);
    TITAN_ASSERT_TRUE(token.is_cancelled());
}

TITAN_TEST(Cancellation, Reset) {
    CancellationSource src;
    auto token1 = src.token();

    src.cancel();
    TITAN_ASSERT_TRUE(token1.is_cancelled());

    src.reset();
    TITAN_ASSERT_FALSE(src.is_cancelled());
    // Old tokens still see cancelled (shared_ptr based)
    // New tokens see not cancelled
    auto token2 = src.token();
    TITAN_ASSERT_FALSE(token2.is_cancelled());
}

TITAN_TEST(Cancellation, CooperativeTask) {
    // Simulate a long-running task that checks cancellation
    CancellationSource src;
    auto token = src.token();
    std::atomic<int> iterations{0};

    std::thread worker([&] {
        for (int i = 0; i < 1000; ++i) {
            if (token.is_cancelled()) break;
            iterations++;
            std::this_thread::sleep_for(microseconds(100));
        }
    });

    std::this_thread::sleep_for(milliseconds(10));
    src.cancel();
    worker.join();

    TITAN_ASSERT_GT(iterations.load(), 0);
    TITAN_ASSERT_LT(iterations.load(), 1000);
}

TITAN_TEST(Cancellation, LinkedSources) {
    CancellationSource src1;
    CancellationSource src2;

    LinkedCancellationSource linked;
    linked.add(src1.token());
    linked.add(src2.token());
    auto token = linked.token();

    TITAN_ASSERT_FALSE(token.is_cancelled());

    // Cancelling either source should cancel the linked token
    src1.cancel();
    // Give a tiny bit of time for the callback to fire
    std::this_thread::sleep_for(milliseconds(1));
    TITAN_ASSERT_TRUE(linked.is_cancelled());
}

TITAN_TEST(Cancellation, DoubleCancel) {
    CancellationSource src;
    std::atomic<int> count{0};
    src.on_cancel([&] { count++; });

    src.cancel();
    src.cancel(); // should be a no-op
    TITAN_ASSERT_EQ(count.load(), 1);
}
