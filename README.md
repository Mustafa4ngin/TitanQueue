# TitanQueue

A high-performance concurrent task execution engine for C++17.

TitanQueue solves the problem of executing interdependent tasks with maximum parallelism. Given a set of tasks with dependency relationships (a Directed Acyclic Graph), TitanQueue automatically determines the optimal execution order, runs independent tasks in parallel using a work-stealing thread pool, handles failures with configurable retry policies, and caches results for incremental re-execution.

## Features

### Core Execution
- **DAG-based dependency resolution** -- Define tasks and their dependencies; TitanQueue figures out what can run in parallel
- **Work-stealing thread pool** -- Idle workers steal tasks from busy workers for optimal load balancing
- **Priority submission** -- High-priority tasks jump to the front of the queue via `submit_priority()` and `submit_high()`
- **Task affinity** -- Sticky, RoundRobin, Random, and LeastLoaded worker assignment strategies
- **Pipeline builder** -- Fluent API for common patterns: fan-out, fan-in, chain, map-reduce, diamond

### Resilience
- **Retry policies** -- Exponential backoff, fixed delay, custom retry strategies, and system-wide retry budgets
- **Circuit breaker** -- Protects downstream services with automatic trip/reset state machine
- **Rate limiting** -- Token bucket and sliding window rate limiters
- **Bulkhead isolation** -- Partition workloads into independent concurrency pools
- **Backpressure** -- BoundedQueue with Block, DropOldest, DropNewest, Reject strategies
- **Graceful drain** -- DrainController for safe shutdown of in-flight tasks

### Observability
- **Execution monitor** -- Real-time tracking of task timings, wait times, and parallelism factor
- **Task timeline** -- Ordered event log (Enqueue, Start, Complete, Fail, Cancel, Timeout, Retry) for debugging
- **Health checker** -- Evaluates system health based on queue depth, failure rate, latency percentiles, utilization
- **Metrics collector** -- Centralized counters, gauges, and histograms with automatic scheduler integration
- **DOT/JSON/Mermaid export** -- Visualize task graphs with Graphviz, JSON, or GitHub-compatible Mermaid diagrams
- **Lifecycle hooks** -- Register callbacks for BeforeExecute, AfterExecute, OnFailure, OnTimeout, OnCancel events

### Data & Scheduling
- **Result caching** -- LRU/FIFO eviction, dependency-aware cascade invalidation, TTL-based auto-expiry
- **Typed futures** -- TitanFuture with `then()`, `on_error()`, `when_all()`, `when_any()` combinators
- **Cron scheduler** -- Periodic task execution with configurable intervals and manual triggers
- **Resource limiting** -- Control concurrent access to shared resources (DB connections, API rate limits)
- **Priority queue** -- Indexed min-heap with O(log n) update and remove
- **Priority aging** -- Prevent task starvation with automatic priority escalation
- **Deadlock detection** -- Identifies and reports deadlock cycles in resource acquisition graphs
- **Watchdog** -- Timeout enforcement with configurable check intervals

### Infrastructure
- **Typed task results** -- Tasks produce typed outputs via `std::any`
- **Task groups** -- Collective wait, cancel, and status for related tasks
- **Serialization** -- JSON import/export for task graph persistence
- **Critical path analysis** -- Find bottleneck tasks that determine total execution time
- **Zero external dependencies** -- Uses only the C++17 standard library

## Use Cases

- **Build systems** -- Compile source files respecting header dependencies
- **Data pipelines** -- ETL workflows with interdependent transformations
- **CI/CD** -- Orchestrate test, build, and deploy steps
- **Scientific computing** -- Parallelize computation graphs
- **Game engines** -- Job systems for frame-parallel workloads
- **Microservices** -- Resilient request orchestration with circuit breakers and rate limiting

## Building

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

## Running Tests

```bash
cd build
./titan_tests
```

## Running Benchmarks

```bash
cd build
./titan_bench
```

## Quick Example

```cpp
#include <titanqueue/titanqueue.hpp>
#include <iostream>

int main() {
    using namespace titanqueue;

    // Create a scheduler with 4 worker threads
    Scheduler sched(4);
    sched.enable_metrics(); // Auto-track completion/failure counts

    // Register lifecycle hooks
    sched.hooks().on(HookEvent::AfterExecute, [](const HookContext& ctx) {
        std::cout << "Completed: " << ctx.task_name << "\n";
    });

    // Define tasks
    auto fetch = sched.add_task("fetch_data", [] {
        return std::any(42);
    });
    auto process = sched.add_task("process", [] {
        return std::any(84);
    });
    auto store = sched.add_task("store", [] {
        return std::any{};
    });

    // Define dependencies
    sched.add_dependency(process, fetch);
    sched.add_dependency(store, process);

    // Execute with maximum parallelism
    sched.execute();

    // Check results
    auto& mc = MetricsCollector::instance();
    std::cout << "Completed: " << mc.counter("tasks.completed") << "\n";
}
```

## Architecture

```
+-------------------+     +-------------------+     +-------------------+
|    Pipeline       |---->|    Scheduler      |---->|   Thread Pool     |
|    Builder        |     | (topo sort+hooks) |     | (work steal+prio) |
+-------------------+     +---------+---------+     +-------------------+
                                    |
                          +---------+---------+
                          |      Graph        |
                          |      (DAG)        |
                          +---------+---------+
                                    |
          +----------+---------+----+----+---------+----------+
          |          |         |         |         |          |
     +----+----+ +--+---+ +---+---+ +---+---+ +--+---+ +----+----+
     |  Cache  | |Monitor| | Retry | | Hooks | |Metrics| |Timeline |
     |(LRU+TTL)| |(stats)| |(budget)| |(events)|(hist) | |(events) |
     +---------+ +-------+ +-------+ +-------+ +------+ +---------+
          |          |         |         |         |          |
     +----+----+ +--+---+ +---+---+ +---+---+ +--+---+ +----+----+
     |Affinity | |Health | |Circuit| | Rate  | | Bulk | | Drain   |
     |(sticky) | |(check)| |Breaker| |Limiter| | head | |(graceful)|
     +---------+ +-------+ +-------+ +-------+ +------+ +---------+
```

## Project Stats

- **Language:** C++17
- **Lines of Code:** 12,000+
- **Test Count:** 580+ (all passing)
- **Source Files:** 60+
- **Modules:** 22+ interdependent modules
- **Benchmarks:** 22 performance benchmarks
- **External Dependencies:** None (C++17 standard library only)

## License

MIT
