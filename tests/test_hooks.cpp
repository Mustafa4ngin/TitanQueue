#include "test_helpers.hpp"
#include <titanqueue/hooks.hpp>
#include <atomic>

using namespace titanqueue;

TITAN_TEST(Hooks, RegisterAndFire) {
    HookRegistry reg;
    std::atomic<int> count{0};

    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });
    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });

    HookContext ctx;
    ctx.task_id = 1;
    reg.fire(HookEvent::BeforeExecute, ctx);

    TITAN_ASSERT_EQ(count.load(), 2);
}

TITAN_TEST(Hooks, EventFiltering) {
    HookRegistry reg;
    std::atomic<int> before{0}, after{0};

    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { before++; });
    reg.on(HookEvent::AfterExecute, [&](const HookContext&) { after++; });

    HookContext ctx;
    reg.fire(HookEvent::BeforeExecute, ctx);

    TITAN_ASSERT_EQ(before.load(), 1);
    TITAN_ASSERT_EQ(after.load(), 0);
}

TITAN_TEST(Hooks, OnAny) {
    HookRegistry reg;
    std::atomic<int> count{0};
    reg.on_any([&](const HookContext&) { count++; });

    HookContext ctx;
    reg.fire(HookEvent::BeforeExecute, ctx);
    reg.fire(HookEvent::AfterExecute, ctx);
    reg.fire(HookEvent::OnFailure, ctx);

    TITAN_ASSERT_EQ(count.load(), 3);
}

TITAN_TEST(Hooks, Remove) {
    HookRegistry reg;
    std::atomic<int> count{0};
    auto id = reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });

    reg.fire(HookEvent::BeforeExecute, {});
    TITAN_ASSERT_EQ(count.load(), 1);

    reg.remove(id);
    reg.fire(HookEvent::BeforeExecute, {});
    TITAN_ASSERT_EQ(count.load(), 1);
}

TITAN_TEST(Hooks, ClearEvent) {
    HookRegistry reg;
    std::atomic<int> count{0};
    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });
    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });
    reg.on(HookEvent::AfterExecute, [&](const HookContext&) { count++; });

    reg.clear(HookEvent::BeforeExecute);
    reg.fire(HookEvent::BeforeExecute, {});
    TITAN_ASSERT_EQ(count.load(), 0);

    reg.fire(HookEvent::AfterExecute, {});
    TITAN_ASSERT_EQ(count.load(), 1);
}

TITAN_TEST(Hooks, ClearAll) {
    HookRegistry reg;
    reg.on(HookEvent::BeforeExecute, [](const HookContext&) {});
    reg.on(HookEvent::AfterExecute, [](const HookContext&) {});
    reg.on_any([](const HookContext&) {});

    TITAN_ASSERT_EQ(reg.total_count(), 3u);
    reg.clear_all();
    TITAN_ASSERT_EQ(reg.total_count(), 0u);
}

TITAN_TEST(Hooks, ContextData) {
    HookRegistry reg;
    std::string captured_name;
    TaskId captured_id = 0;

    reg.on(HookEvent::BeforeExecute, [&](const HookContext& ctx) {
        captured_name = ctx.task_name;
        captured_id = ctx.task_id;
    });

    HookContext ctx;
    ctx.task_id = 42;
    ctx.task_name = "my_task";
    reg.fire(HookEvent::BeforeExecute, ctx);

    TITAN_ASSERT_EQ(captured_name, std::string("my_task"));
    TITAN_ASSERT_EQ(captured_id, 42u);
}

TITAN_TEST(Hooks, CallbackExceptionSwallowed) {
    HookRegistry reg;
    std::atomic<int> count{0};
    reg.on(HookEvent::BeforeExecute, [](const HookContext&) {
        throw std::runtime_error("hook error");
    });
    reg.on(HookEvent::BeforeExecute, [&](const HookContext&) { count++; });

    // First hook throws, second should still fire
    reg.fire(HookEvent::BeforeExecute, {});
    TITAN_ASSERT_EQ(count.load(), 1);
}

TITAN_TEST(Hooks, Count) {
    HookRegistry reg;
    reg.on(HookEvent::BeforeExecute, [](const HookContext&) {});
    reg.on(HookEvent::BeforeExecute, [](const HookContext&) {});
    reg.on(HookEvent::AfterExecute, [](const HookContext&) {});

    TITAN_ASSERT_EQ(reg.count(HookEvent::BeforeExecute), 2u);
    TITAN_ASSERT_EQ(reg.count(HookEvent::AfterExecute), 1u);
    TITAN_ASSERT_EQ(reg.count(HookEvent::OnFailure), 0u);
}

TITAN_TEST(Hooks, EventStrings) {
    TITAN_ASSERT_EQ(std::string(hook_event_str(HookEvent::BeforeExecute)),
                    std::string("BeforeExecute"));
    TITAN_ASSERT_EQ(std::string(hook_event_str(HookEvent::OnComplete)),
                    std::string("OnComplete"));
}
