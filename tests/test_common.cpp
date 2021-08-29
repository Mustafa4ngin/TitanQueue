#include "test_helpers.hpp"
#include <titanqueue/common.hpp>
#include <titanqueue/result.hpp>
#include <titanqueue/task.hpp>
#include <thread>
#include <set>

using namespace titanqueue;

// --- TaskState ---
TITAN_TEST(Common, TaskStateStrings) {
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Pending)), std::string("Pending"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Ready)), std::string("Ready"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Running)), std::string("Running"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Completed)), std::string("Completed"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Failed)), std::string("Failed"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Cancelled)), std::string("Cancelled"));
    TITAN_ASSERT_EQ(std::string(task_state_str(TaskState::Retrying)), std::string("Retrying"));
}

TITAN_TEST(Common, TaskPriorityStrings) {
    TITAN_ASSERT_EQ(std::string(task_priority_str(TaskPriority::Low)), std::string("Low"));
    TITAN_ASSERT_EQ(std::string(task_priority_str(TaskPriority::Normal)), std::string("Normal"));
    TITAN_ASSERT_EQ(std::string(task_priority_str(TaskPriority::High)), std::string("High"));
    TITAN_ASSERT_EQ(std::string(task_priority_str(TaskPriority::Critical)), std::string("Critical"));
}

TITAN_TEST(Common, PriorityOrdering) {
    TITAN_ASSERT_LT(static_cast<int>(TaskPriority::Low), static_cast<int>(TaskPriority::Normal));
    TITAN_ASSERT_LT(static_cast<int>(TaskPriority::Normal), static_cast<int>(TaskPriority::High));
    TITAN_ASSERT_LT(static_cast<int>(TaskPriority::High), static_cast<int>(TaskPriority::Critical));
}

// --- IdGenerator ---
TITAN_TEST(Common, IdGeneratorSequential) {
    IdGenerator gen;
    auto a = gen.next();
    auto b = gen.next();
    auto c = gen.next();
    TITAN_ASSERT_EQ(a, 1u);
    TITAN_ASSERT_EQ(b, 2u);
    TITAN_ASSERT_EQ(c, 3u);
}

TITAN_TEST(Common, IdGeneratorNeverZero) {
    IdGenerator gen;
    for (int i = 0; i < 100; ++i) {
        TITAN_ASSERT_NE(gen.next(), INVALID_TASK_ID);
    }
}

TITAN_TEST(Common, IdGeneratorCurrent) {
    IdGenerator gen;
    TITAN_ASSERT_EQ(gen.current(), 0u);
    gen.next();
    TITAN_ASSERT_EQ(gen.current(), 1u);
    gen.next();
    gen.next();
    TITAN_ASSERT_EQ(gen.current(), 3u);
}

TITAN_TEST(Common, IdGeneratorThreadSafe) {
    IdGenerator gen;
    constexpr int N = 1000;
    std::vector<TaskId> ids1(N), ids2(N);
    std::thread t1([&] { for (int i = 0; i < N; ++i) ids1[i] = gen.next(); });
    std::thread t2([&] { for (int i = 0; i < N; ++i) ids2[i] = gen.next(); });
    t1.join();
    t2.join();
    std::set<TaskId> all(ids1.begin(), ids1.end());
    all.insert(ids2.begin(), ids2.end());
    TITAN_ASSERT_EQ(all.size(), static_cast<size_t>(2 * N));
}

// --- Error types ---
TITAN_TEST(Common, TitanError) {
    TITAN_ASSERT_THROWS(throw TitanError("test error"), TitanError);
}

TITAN_TEST(Common, CycleError) {
    CycleError e("A -> B -> A");
    TITAN_ASSERT(std::string(e.what()).find("Cycle detected") != std::string::npos);
}

TITAN_TEST(Common, TaskNotFoundError) {
    TaskNotFoundError e(42);
    TITAN_ASSERT_EQ(e.task_id(), 42u);
    TITAN_ASSERT(std::string(e.what()).find("42") != std::string::npos);
}

TITAN_TEST(Common, DuplicateEdgeError) {
    DuplicateEdgeError e(1, 2);
    TITAN_ASSERT_EQ(e.from(), 1u);
    TITAN_ASSERT_EQ(e.to(), 2u);
}

TITAN_TEST(Common, TaskFailedError) {
    TaskFailedError e(5, "segfault");
    TITAN_ASSERT_EQ(e.task_id(), 5u);
    TITAN_ASSERT(std::string(e.what()).find("segfault") != std::string::npos);
}

// --- Result<T> ---
TITAN_TEST(Result, OkInt) {
    auto r = Result<int>::ok(42);
    TITAN_ASSERT_TRUE(r.is_ok());
    TITAN_ASSERT_FALSE(r.is_err());
    TITAN_ASSERT_EQ(r.value(), 42);
}

TITAN_TEST(Result, ErrInt) {
    auto r = Result<int>::err("bad");
    TITAN_ASSERT_TRUE(r.is_err());
    TITAN_ASSERT_EQ(r.error_msg(), std::string("bad"));
}

TITAN_TEST(Result, ValueOrOk) {
    auto r = Result<int>::ok(10);
    TITAN_ASSERT_EQ(r.value_or(99), 10);
}

TITAN_TEST(Result, ValueOrErr) {
    auto r = Result<int>::err("fail");
    TITAN_ASSERT_EQ(r.value_or(99), 99);
}

TITAN_TEST(Result, MapOk) {
    auto r = Result<int>::ok(5).map([](int x) { return x * 2; });
    TITAN_ASSERT_EQ(r.value(), 10);
}

TITAN_TEST(Result, MapErr) {
    auto r = Result<int>::err("oops").map([](int x) { return x * 2; });
    TITAN_ASSERT_TRUE(r.is_err());
}

TITAN_TEST(Result, AndThenOk) {
    auto r = Result<int>::ok(3).and_then([](int x) {
        return Result<std::string>::ok(std::to_string(x));
    });
    TITAN_ASSERT_EQ(r.value(), std::string("3"));
}

TITAN_TEST(Result, AndThenErr) {
    auto r = Result<int>::err("bad").and_then([](int x) {
        return Result<std::string>::ok(std::to_string(x));
    });
    TITAN_ASSERT_TRUE(r.is_err());
}

TITAN_TEST(Result, MapErrTransform) {
    auto r = Result<int>::err("x").map_err([](const std::string& s) {
        return "ERROR: " + s;
    });
    TITAN_ASSERT_EQ(r.error_msg(), std::string("ERROR: x"));
}

TITAN_TEST(Result, VoidOk) {
    auto r = Result<void>::ok();
    TITAN_ASSERT_TRUE(r.is_ok());
    TITAN_ASSERT_NO_THROW(r.value());
}

TITAN_TEST(Result, VoidErr) {
    auto r = Result<void>::err("void error");
    TITAN_ASSERT_TRUE(r.is_err());
    TITAN_ASSERT_EQ(r.error_msg(), std::string("void error"));
}

TITAN_TEST(Result, ValueThrowsOnErr) {
    auto r = Result<int>::err("nope");
    TITAN_ASSERT_THROWS(r.value(), TitanError);
}

TITAN_TEST(Result, ErrorMsgThrowsOnOk) {
    auto r = Result<int>::ok(1);
    TITAN_ASSERT_THROWS(r.error_msg(), TitanError);
}

TITAN_TEST(Result, OrElseRecover) {
    auto r = Result<int>::err("oops").or_else([](const std::string&) {
        return Result<int>::ok(0);
    });
    TITAN_ASSERT_EQ(r.value(), 0);
}

TITAN_TEST(Result, OrElsePassthrough) {
    auto r = Result<int>::ok(10).or_else([](const std::string&) {
        return Result<int>::ok(0);
    });
    TITAN_ASSERT_EQ(r.value(), 10);
}

TITAN_TEST(Result, StringResult) {
    auto r = Result<std::string>::ok("hello");
    auto mapped = r.map([](const std::string& s) { return s.size(); });
    TITAN_ASSERT_EQ(mapped.value(), 5u);
}

// --- TaskDescriptor ---
TITAN_TEST(Task, DefaultState) {
    TaskDescriptor t;
    TITAN_ASSERT_EQ(t.id, INVALID_TASK_ID);
    TITAN_ASSERT_EQ(static_cast<int>(t.state), static_cast<int>(TaskState::Pending));
    TITAN_ASSERT_EQ(t.retry_count, 0);
}

TITAN_TEST(Task, MarkRunning) {
    TaskDescriptor t;
    t.mark_running();
    TITAN_ASSERT_EQ(static_cast<int>(t.state), static_cast<int>(TaskState::Running));
}

TITAN_TEST(Task, MarkCompleted) {
    TaskDescriptor t;
    t.mark_running();
    t.mark_completed(std::any(42));
    TITAN_ASSERT_EQ(static_cast<int>(t.state), static_cast<int>(TaskState::Completed));
    TITAN_ASSERT_EQ(std::any_cast<int>(t.result), 42);
}

TITAN_TEST(Task, MarkFailed) {
    TaskDescriptor t;
    t.mark_running();
    t.mark_failed("error");
    TITAN_ASSERT_EQ(static_cast<int>(t.state), static_cast<int>(TaskState::Failed));
    TITAN_ASSERT_EQ(t.error_message, std::string("error"));
}

TITAN_TEST(Task, CanRetry) {
    TaskDescriptor t;
    t.max_retries = 2;
    TITAN_ASSERT_TRUE(t.can_retry());
    t.mark_retrying();
    TITAN_ASSERT_TRUE(t.can_retry());
    t.mark_retrying();
    TITAN_ASSERT_FALSE(t.can_retry());
}

TITAN_TEST(Task, ExecutionTime) {
    TaskDescriptor t;
    t.mark_running();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    t.mark_completed(std::any{});
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t.execution_time()).count();
    TITAN_ASSERT_GE(ms, 3);
}

// --- TaskBuilder ---
TITAN_TEST(TaskBuilder, Build) {
    IdGenerator gen;
    auto desc = TaskBuilder(gen)
        .name("my_task")
        .priority(TaskPriority::High)
        .max_retries(3)
        .resource_group("db")
        .work([] { return std::any(42); })
        .build();

    TITAN_ASSERT_NE(desc.id, INVALID_TASK_ID);
    TITAN_ASSERT_EQ(desc.name, std::string("my_task"));
    TITAN_ASSERT_EQ(static_cast<int>(desc.priority), static_cast<int>(TaskPriority::High));
    TITAN_ASSERT_EQ(desc.max_retries, 3);
    TITAN_ASSERT_EQ(desc.resource_group, std::string("db"));
}

TITAN_TEST(TaskBuilder, UniqueIds) {
    IdGenerator gen;
    auto d1 = TaskBuilder(gen).name("a").build();
    auto d2 = TaskBuilder(gen).name("b").build();
    TITAN_ASSERT_NE(d1.id, d2.id);
}

TITAN_TEST(Task, MarkCancelled) {
    TaskDescriptor t;
    t.mark_cancelled();
    TITAN_ASSERT_EQ(static_cast<int>(t.state), static_cast<int>(TaskState::Cancelled));
}

TITAN_TEST(Task, WaitTime) {
    TaskDescriptor t;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto wt = std::chrono::duration_cast<std::chrono::milliseconds>(t.wait_time()).count();
    TITAN_ASSERT_GE(wt, 3);
}

TITAN_TEST(Task, TimeoutDetection) {
    TaskDescriptor t;
    t.timeout = std::chrono::milliseconds(10);
    t.mark_running();
    TITAN_ASSERT_FALSE(t.is_timed_out());
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    TITAN_ASSERT_TRUE(t.is_timed_out());
}
