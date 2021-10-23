#include "test_helpers.hpp"
#include <titanqueue/drain.hpp>
#include <thread>
#include <chrono>
#include <atomic>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(Drain, InitialState) {
    DrainController dc;
    TITAN_ASSERT_TRUE(dc.accepts_new_tasks());
    TITAN_ASSERT_FALSE(dc.is_draining());
    TITAN_ASSERT_FALSE(dc.is_drained());
    TITAN_ASSERT_EQ(dc.in_flight_count(), 0u);
}

TITAN_TEST(Drain, BeginDrainNoTasks) {
    DrainController dc;
    dc.begin_drain();
    // No in-flight tasks, should be immediately drained
    TITAN_ASSERT_TRUE(dc.is_drained());
    TITAN_ASSERT_FALSE(dc.accepts_new_tasks());
}

TITAN_TEST(Drain, DrainWithInFlight) {
    DrainController dc;
    dc.task_started();
    dc.task_started();

    dc.begin_drain();
    TITAN_ASSERT_TRUE(dc.is_draining());
    TITAN_ASSERT_FALSE(dc.is_drained());

    dc.task_finished();
    TITAN_ASSERT_TRUE(dc.is_draining());

    dc.task_finished();
    TITAN_ASSERT_TRUE(dc.is_drained());
}

TITAN_TEST(Drain, DrainForTimeout) {
    DrainController dc;
    dc.task_started(); // keep something in-flight

    bool drained = dc.drain_for(milliseconds(20));
    TITAN_ASSERT_FALSE(drained);

    dc.task_finished();
}

TITAN_TEST(Drain, DrainForSuccess) {
    DrainController dc;
    dc.task_started();

    std::thread t([&] {
        std::this_thread::sleep_for(milliseconds(20));
        dc.task_finished();
    });

    bool drained = dc.drain_for(milliseconds(200));
    TITAN_ASSERT_TRUE(drained);
    t.join();
}

TITAN_TEST(Drain, CancelDrain) {
    DrainController dc;
    dc.task_started();
    dc.begin_drain();
    TITAN_ASSERT_TRUE(dc.is_draining());

    dc.cancel_drain();
    TITAN_ASSERT_TRUE(dc.accepts_new_tasks());

    dc.task_finished();
}

TITAN_TEST(Drain, OnDrainCallback) {
    DrainController dc;
    std::atomic<bool> fired{false};
    dc.on_drain_complete([&] { fired = true; });

    dc.task_started();
    dc.begin_drain();
    TITAN_ASSERT_FALSE(fired.load());

    dc.task_finished();
    TITAN_ASSERT_TRUE(fired.load());
}

TITAN_TEST(Drain, StateString) {
    TITAN_ASSERT_EQ(std::string(drain_state_str(DrainController::DrainState::Running)),
                    std::string("Running"));
    TITAN_ASSERT_EQ(std::string(drain_state_str(DrainController::DrainState::Draining)),
                    std::string("Draining"));
    TITAN_ASSERT_EQ(std::string(drain_state_str(DrainController::DrainState::Drained)),
                    std::string("Drained"));
}

TITAN_TEST(Drain, InFlightTracking) {
    DrainController dc;
    dc.task_started();
    dc.task_started();
    dc.task_started();
    TITAN_ASSERT_EQ(dc.in_flight_count(), 3u);

    dc.task_finished();
    TITAN_ASSERT_EQ(dc.in_flight_count(), 2u);

    dc.task_finished();
    dc.task_finished();
    TITAN_ASSERT_EQ(dc.in_flight_count(), 0u);
}
