cmake_minimum_required(VERSION 3.14)
project(TitanQueue VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TITAN_BUILD_TESTS "Build test suite" ON)
option(TITAN_BUILD_BENCH "Build benchmarks" ON)

# Library sources
set(TITAN_SOURCES
    src/graph.cpp
    src/thread_pool.cpp
    src/scheduler.cpp
    src/priority_queue.cpp
    src/cache.cpp
    src/retry.cpp
    src/resource.cpp
    src/monitor.cpp
    src/pipeline.cpp
    src/exporter.cpp
    src/barrier.cpp
    src/future.cpp
    src/watchdog.cpp
    src/cancellation.cpp
    src/rate_limiter.cpp
    src/circuit_breaker.cpp
    src/hooks.cpp
    src/task_group.cpp
    src/histogram.cpp
    src/cron.cpp
    src/deadlock_detector.cpp
    src/serializer.cpp
    src/priority_aging.cpp
    src/drain.cpp
    src/metrics.cpp
    src/bulkhead.cpp
    src/retry_budget.cpp
    src/affinity.cpp
    src/timeline.cpp
    src/health.cpp
)

add_library(titanqueue STATIC ${TITAN_SOURCES})
target_include_directories(titanqueue PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
find_package(Threads REQUIRED)
target_link_libraries(titanqueue PUBLIC Threads::Threads)

if(TITAN_BUILD_TESTS)
    enable_testing()

    set(TITAN_TEST_SOURCES
        tests/test_main.cpp
        tests/test_common.cpp
        tests/test_graph.cpp
        tests/test_thread_pool.cpp
        tests/test_future.cpp
        tests/test_scheduler.cpp
        tests/test_priority_queue.cpp
        tests/test_cache.cpp
        tests/test_retry.cpp
        tests/test_resource.cpp
        tests/test_monitor.cpp
        tests/test_pipeline.cpp
        tests/test_exporter.cpp
        tests/test_barrier.cpp
        tests/test_watchdog.cpp
        tests/test_cancellation.cpp
        tests/test_rate_limiter.cpp
        tests/test_circuit_breaker.cpp
        tests/test_hooks.cpp
        tests/test_task_group.cpp
        tests/test_histogram.cpp
        tests/test_backpressure.cpp
        tests/test_cron.cpp
        tests/test_deadlock_detector.cpp
        tests/test_serializer.cpp
        tests/test_priority_aging.cpp
        tests/test_drain.cpp
        tests/test_metrics.cpp
        tests/test_bulkhead.cpp
        tests/test_retry_budget.cpp
        tests/test_integration.cpp
        tests/test_affinity.cpp
        tests/test_timeline.cpp
        tests/test_health.cpp
        tests/test_stress.cpp
    )

    add_executable(titan_tests ${TITAN_TEST_SOURCES})
    target_link_libraries(titan_tests PRIVATE titanqueue)
    add_test(NAME all_tests COMMAND titan_tests)
endif()

if(TITAN_BUILD_BENCH)
    add_executable(titan_bench bench/bench_main.cpp)
    target_link_libraries(titan_bench PRIVATE titanqueue)
endif()
