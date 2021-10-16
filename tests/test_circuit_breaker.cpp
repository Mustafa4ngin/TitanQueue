#include "test_helpers.hpp"
#include <titanqueue/circuit_breaker.hpp>
#include <thread>
#include <chrono>

using namespace titanqueue;
using namespace std::chrono;

TITAN_TEST(CircuitBreaker, InitialState) {
    CircuitBreaker cb("test");
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Closed));
    TITAN_ASSERT_EQ(cb.name(), std::string("test"));
}

TITAN_TEST(CircuitBreaker, SuccessKeepsClosed) {
    CircuitBreaker cb("test");
    int result = cb.execute([]() { return 42; });
    TITAN_ASSERT_EQ(result, 42);
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Closed));
}

TITAN_TEST(CircuitBreaker, FailuresOpenCircuit) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 3;
    cfg.reset_timeout = seconds(60);
    CircuitBreaker cb("test", cfg);

    for (int i = 0; i < 3; ++i) {
        try {
            cb.execute([]() -> int { throw std::runtime_error("fail"); });
        } catch (...) {}
    }

    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));
}

TITAN_TEST(CircuitBreaker, OpenRejectsRequests) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    cfg.reset_timeout = seconds(60);
    CircuitBreaker cb("test", cfg);

    // Trip the breaker
    for (int i = 0; i < 2; ++i) {
        try { cb.execute([]() -> int { throw std::runtime_error("fail"); }); }
        catch (...) {}
    }

    // Now requests should be rejected
    TITAN_ASSERT_THROWS(cb.execute([]() { return 1; }), TitanError);
}

TITAN_TEST(CircuitBreaker, HalfOpenTransition) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    cfg.reset_timeout = milliseconds(50);
    cfg.success_threshold = 1;
    CircuitBreaker cb("test", cfg);

    // Trip
    for (int i = 0; i < 2; ++i) {
        try { cb.execute([]() -> int { throw std::runtime_error("fail"); }); }
        catch (...) {}
    }
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));

    // Wait for reset timeout
    std::this_thread::sleep_for(milliseconds(60));

    // Should transition to half-open
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::HalfOpen));
}

TITAN_TEST(CircuitBreaker, HalfOpenRecovery) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    cfg.reset_timeout = milliseconds(30);
    cfg.success_threshold = 2;
    CircuitBreaker cb("test", cfg);

    // Trip
    for (int i = 0; i < 2; ++i) {
        try { cb.execute([]() -> int { throw std::runtime_error("fail"); }); }
        catch (...) {}
    }

    std::this_thread::sleep_for(milliseconds(40));

    // Two successes should close the circuit
    cb.execute([]() { return 1; });
    cb.execute([]() { return 1; });

    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Closed));
}

TITAN_TEST(CircuitBreaker, HalfOpenFailureReopens) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    cfg.reset_timeout = milliseconds(30);
    cfg.success_threshold = 3;
    CircuitBreaker cb("test", cfg);

    // Trip
    for (int i = 0; i < 2; ++i) {
        try { cb.execute([]() -> int { throw std::runtime_error("fail"); }); }
        catch (...) {}
    }

    std::this_thread::sleep_for(milliseconds(40));

    // Failure in half-open should reopen
    try { cb.execute([]() -> int { throw std::runtime_error("fail again"); }); }
    catch (...) {}

    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));
}

TITAN_TEST(CircuitBreaker, Stats) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 3;
    CircuitBreaker cb("test", cfg);

    cb.execute([]() { return 1; });
    cb.execute([]() { return 2; });
    try { cb.execute([]() -> int { throw std::runtime_error("x"); }); }
    catch (...) {}

    auto s = cb.stats();
    TITAN_ASSERT_EQ(s.total_requests, 3u);
    TITAN_ASSERT_EQ(s.total_successes, 2u);
    TITAN_ASSERT_EQ(s.total_failures, 1u);
}

TITAN_TEST(CircuitBreaker, Reset) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    CircuitBreaker cb("test", cfg);

    // Trip
    for (int i = 0; i < 2; ++i) {
        try { cb.execute([]() -> int { throw std::runtime_error("fail"); }); }
        catch (...) {}
    }
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));

    cb.reset();
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Closed));

    // Should work again
    int r = cb.execute([]() { return 99; });
    TITAN_ASSERT_EQ(r, 99);
}

TITAN_TEST(CircuitBreaker, ForceState) {
    CircuitBreaker cb("test");
    cb.force_state(CircuitState::Open);
    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));
}

TITAN_TEST(CircuitBreaker, FailurePredicate) {
    CircuitBreakerConfig cfg;
    cfg.failure_threshold = 2;
    cfg.failure_predicate = [](const std::exception& e) {
        return std::string(e.what()) == "real_failure";
    };
    CircuitBreaker cb("test", cfg);

    // This shouldn't count as a failure
    try { cb.execute([]() -> int { throw std::runtime_error("transient"); }); }
    catch (...) {}
    try { cb.execute([]() -> int { throw std::runtime_error("transient"); }); }
    catch (...) {}

    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Closed));

    // These should count
    try { cb.execute([]() -> int { throw std::runtime_error("real_failure"); }); }
    catch (...) {}
    try { cb.execute([]() -> int { throw std::runtime_error("real_failure"); }); }
    catch (...) {}

    TITAN_ASSERT_EQ(static_cast<int>(cb.state()), static_cast<int>(CircuitState::Open));
}

TITAN_TEST(CircuitBreaker, StateString) {
    TITAN_ASSERT_EQ(std::string(circuit_state_str(CircuitState::Closed)), std::string("Closed"));
    TITAN_ASSERT_EQ(std::string(circuit_state_str(CircuitState::Open)), std::string("Open"));
    TITAN_ASSERT_EQ(std::string(circuit_state_str(CircuitState::HalfOpen)), std::string("HalfOpen"));
}
