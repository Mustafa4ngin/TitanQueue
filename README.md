# TitanQueue

A high-performance concurrent task execution engine for C++17.

TitanQueue solves the problem of executing interdependent tasks with maximum parallelism. Given a set of tasks with dependency relationships (a Directed Acyclic Graph), TitanQueue automatically determines the optimal execution order, runs independent tasks in parallel using a work-stealing thread pool, handles failures with configurable retry policies, and caches results for incremental re-execution.

## Features

- **DAG-based dependency resolution** — Define tasks and their dependencies; TitanQueue figures out what can run in parallel
- **Work-stealing thread pool** — Idle workers steal tasks from busy workers for optimal load balancing
- **Typed task results** — Tasks produce typed outputs that flow to dependent tasks
- **Result caching** — Cache task outputs and invalidate only what changed for incremental execution
- **Critical path analysis** — Find bottleneck tasks that determine total execution time
- **Retry policies** — Exponential backoff, fixed delay, and custom retry strategies
- **Resource limiting** — Control concurrent access to shared resources (DB connections, API rate limits)
- **Pipeline builder** — Fluent API for common patterns: fan-out, fan-in, chain, map-reduce
- **DOT/JSON export** — Visualize task graphs with Graphviz
- **Zero external dependencies** — Uses only the C++17 standard library

## Use Cases

- **Build systems** — Compile source files respecting header dependencies
- **Data pipelines** — ETL workflows with interdependent transformations
- **CI/CD** — Orchestrate test, build, and deploy steps
- **Scientific computing** — Parallelize computation graphs
- **Game engines** — Job systems for frame-parallel workloads

## Building

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

## Running Tests

```bash
cd build
make test
# or directly:
./titan_tests
```

## Quick Example

```cpp
#include <titanqueue/pipeline.hpp>
#include <titanqueue/scheduler.hpp>
#include <iostream>

int main() {
    using namespace titanqueue;

    Scheduler sched(4); // 4 worker threads

    auto t1 = sched.add_task("fetch_data", [] { return 42; });
    auto t2 = sched.add_task("process", [](int x) { return x * 2; });
    auto t3 = sched.add_task("store", [](int x) { std::cout << x << "\n"; });

    sched.add_dependency(t2, t1);
    sched.add_dependency(t3, t2);

    sched.execute(); // Runs in topological order with maximum parallelism
}
```

## Architecture

```
┌─────────────┐     ┌─────────────┐     ┌──────────────┐
│  Pipeline    │────>│  Scheduler  │────>│  Thread Pool │
│  Builder     │     │  (topo sort)│     │  (work steal)│
└─────────────┘     └──────┬──────┘     └──────────────┘
                           │
                    ┌──────┴──────┐
                    │    Graph    │
                    │   (DAG)     │
                    └──────┬──────┘
                           │
              ┌────────────┼────────────┐
              │            │            │
        ┌─────┴─────┐ ┌───┴───┐ ┌─────┴─────┐
        │   Cache   │ │Monitor│ │  Retry    │
        │(LRU+deps) │ │(stats)│ │ (backoff) │
        └───────────┘ └───────┘ └───────────┘
```

## Project Stats

- **Language:** C++17
- **Lines of Code:** 7,800+
- **Test Count:** 301 (all passing)
- **Source Files:** 45+
- **Modules:** 12 interdependent modules
- **External Dependencies:** None (C++17 standard library only)

## License

MIT
