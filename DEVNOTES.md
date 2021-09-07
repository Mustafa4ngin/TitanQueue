# TitanQueue - Developer Notes

## Overview

TitanQueue is a high-performance concurrent task execution engine written in C++17. Given a set of tasks with dependency relationships (a DAG), TitanQueue resolves the optimal execution order, runs independent tasks in parallel using a work-stealing thread pool, handles failures with configurable retry policies, and caches results for incremental re-execution.

**Language:** C++17
**Build:** CMake 3.14+ / Make
**Test Framework:** Custom assertion-based (tests/test_helpers.hpp)

## Build & Test

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
./titan_tests    # Run all tests (301 tests)
./titan_bench    # Run benchmarks
```

## Module-by-Module File Descriptions

### Core Types (include/titanqueue/)

| File | Lines | Description |
|------|-------|-------------|
| `common.hpp` | ~155 | Core types: TaskId, TaskState enum, TaskPriority enum, error hierarchy (TitanError, CycleError, TaskNotFoundError, DuplicateEdgeError, TaskFailedError, TimeoutError), IdGenerator with atomic counter, TaskConfig |
| `result.hpp` | ~117 | Result<T> monad: ok/err construction, map/and_then/or_else/map_err combinators, Result<void> specialization |
| `task.hpp` | ~132 | TaskDescriptor with lifecycle management (Pending->Ready->Running->Completed/Failed), TaskBuilder fluent API |
| `titanqueue.hpp` | ~17 | Umbrella header including all modules |

### Graph Module

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/graph.hpp` | ~72 | TaskGraph class declaration: DAG with weighted nodes/edges, topological operations, ancestor/descendant queries |
| `src/graph.cpp` | ~370 | Implementation: Kahn's topological sort, DFS cycle detection (white-gray-black), Tarjan SCC, critical path via longest-path, transitive reduction via BFS reachability, transitive closure, subgraph extraction, merge |

### Thread Pool

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/thread_pool.hpp` | ~95 | WorkStealingDeque (LIFO pop, FIFO steal), ThreadPool with per-worker deques, PoolStats/WorkerStats |
| `src/thread_pool.cpp` | ~115 | Worker loop: own queue -> global queue -> steal from others. Round-robin initial distribution, condition variable for idle workers |

### Future/Promise

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/future.hpp` | ~280 | SharedState for synchronization, TitanPromise<T>/TitanFuture<T> with then() chains, on_error(), when_all/when_any combinators |
| `src/future.cpp` | ~75 | SharedState implementation: mutex-based wait/signal, callback registration and firing |

### Scheduler (Core Engine)

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/scheduler.hpp` | ~90 | Scheduler class: DAG-based execution engine combining Graph + ThreadPool. ExecutionPolicy (Parallel/Sequential), FailurePolicy (FailFast/CancelDependents/ContinueAll) |
| `src/scheduler.cpp` | ~210 | Topological dispatch: tasks become Ready when all predecessors complete. Failure cascading via BFS on descendants. Execute blocks until all tasks finish |

### Priority Queue

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/priority_queue.hpp` | ~160 | IndexedPriorityQueue<T>: binary heap with index map for O(log n) push/pop, O(1) contains, O(log n) update (decrease-key), O(log n) remove |
| `src/priority_queue.cpp` | ~14 | Explicit template instantiations for int/double |

### Resource Limiter

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/resource.hpp` | ~80 | Semaphore (counting), ResourceLimiter (named resource pools), ResourceGuard (RAII) |
| `src/resource.cpp` | ~115 | Semaphore with condition variable blocking, ResourceLimiter with per-resource stats tracking |

### Cache

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/cache.hpp` | ~70 | ResultCache: LRU/FIFO eviction, dependency-based cascade invalidation, hit/miss/eviction stats |
| `src/cache.cpp` | ~125 | LRU via doubly-linked list + hash map. Cascade invalidation via BFS on internal dependency graph |

### Retry Engine

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/retry.hpp` | ~100 | RetryPolicy (Fixed/Linear/Exponential/ExponentialWithJitter), RetryEngine with configurable should_retry filter |
| `src/retry.cpp` | ~45 | Delay computation for each backoff strategy with max_delay capping |

### Monitor

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/monitor.hpp` | ~75 | ExecutionMonitor: per-task timing, GanttEntry for visualization, Summary stats, utilization/bottleneck analysis |
| `src/monitor.cpp` | ~130 | Timing recording, critical path computation using actual execution times as weights, parallelism factor = total_exec / makespan |

### Pipeline Builder

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/pipeline.hpp` | ~80 | PipelineBuilder: fluent API for chain, fan_out, fan_in, diamond, map_reduce patterns |
| `src/pipeline.cpp` | ~155 | Stage construction with name-based referencing, build_graph() produces TaskGraph, build_tasks() produces TaskDescriptor map |

### Exporter

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/exporter.hpp` | ~60 | DotExporter (Graphviz DOT) and JsonExporter with configurable styling |
| `src/exporter.cpp` | ~175 | DOT output with state-colored nodes, JSON export for graphs, monitor summaries, and Gantt data |

### Barrier / Synchronization

| File | Lines | Description |
|------|-------|-------------|
| `include/titanqueue/barrier.hpp` | ~60 | CountdownLatch, reusable Barrier with generation tracking, OnceFlag (call-once), SpinLock |
| `src/barrier.cpp` | ~70 | Barrier with generation-based reuse, CountdownLatch with condition variable signaling |

### Tests

| File | Tests | Description |
|------|-------|-------------|
| `tests/test_helpers.hpp` | - | Custom test framework: TITAN_TEST macro, TITAN_ASSERT_*, TestRunner |
| `tests/test_main.cpp` | - | Test entry point |
| `tests/test_common.cpp` | 39 | TaskState, TaskPriority, IdGenerator, errors, Result<T>, TaskDescriptor, TaskBuilder |
| `tests/test_graph.cpp` | 40 | Topo sort, SCC, critical path, transitive reduction/closure, ancestors/descendants, subgraph, merge |
| `tests/test_thread_pool.cpp` | 22 | Submit, parallel execution, stats, exception propagation, work-stealing deque |
| `tests/test_future.cpp` | 24 | Promise/Future, then chains, when_all/when_any, concurrent resolve |
| `tests/test_scheduler.cpp` | 25 | Dependencies, failure policies, cycle detection, large DAGs |
| `tests/test_priority_queue.cpp` | 20 | Min/max heap, update, remove, large queue |
| `tests/test_cache.cpp` | 19 | LRU/FIFO eviction, cascade invalidation, stats |
| `tests/test_retry.cpp` | 13 | Backoff strategies, retry filter, delay computation |
| `tests/test_resource.cpp` | 18 | Semaphore, ResourceLimiter, ResourceGuard RAII |
| `tests/test_monitor.cpp` | 16 | Timing, summary, parallelism, bottlenecks, Gantt, critical path |
| `tests/test_pipeline.cpp` | 20 | All patterns, error cases, graph construction |
| `tests/test_exporter.cpp` | 10 | DOT/JSON output validation |
| `tests/test_barrier.cpp` | 18 | Latch, barrier, OnceFlag, SpinLock |
| `tests/test_integration.cpp` | 17 | End-to-end scenarios, stress tests |
| **Total** | **301** | |

### Benchmarks

| File | Description |
|------|-------------|
| `bench/bench_main.cpp` | 10 benchmarks: ThreadPool throughput, graph topo sort, priority queue, cache, scheduler (linear/wide DAG), SpinLock contention, CountdownLatch, SCC |

## Module Dependency Chain

```
common.hpp ←── task.hpp ←── scheduler.hpp
     ↑              ↑            ↑
     │              │            ├── graph.hpp ←── monitor.hpp
     │              │            ├── thread_pool.hpp
     │              │            └── pipeline.hpp ←── exporter.hpp
     │              │
     ├── result.hpp │
     └── future.hpp ┘
           ↑
     priority_queue.hpp (standalone)
     cache.hpp ←── (uses graph dep chain for cascade)
     retry.hpp (standalone)
     resource.hpp (standalone)
     barrier.hpp (standalone)
```

**Cross-cutting concerns:**
- Changing `TaskState` enum affects: scheduler, monitor, exporter, test_helpers
- Changing `TaskGraph` API affects: scheduler, pipeline, exporter, monitor
- Changing `ThreadPool` API affects: scheduler
- Changing `TaskId` type affects: everything
- Changing error hierarchy affects: all modules that throw

## Dockerfile

`environment/Dockerfile` uses `gcc:13.3` with cmake/make. Builds in `/testbed/TitanQueue/build/`.

## Task Writing Notes

- `graph.hpp:topological_sort()` uses Kahn's algorithm with min-heap tie-breaking (line ~180). Changing to DFS-based would break deterministic ordering tests.
- `thread_pool.cpp:worker_loop()` (line ~72) uses 1ms condition variable timeout for idle workers. Changing this affects benchmark results.
- `scheduler.cpp:dispatch_ready_tasks()` (line ~145) holds mtx_ while checking predecessor states. This is a potential contention point for very large DAGs.
- `cache.cpp:invalidate_cascade()` (line ~85) uses BFS, so deeply nested dependency chains have O(n) traversal.
- `future.hpp:when_all()` (line ~185) captures shared_ptr for thread safety. The counter uses atomic decrement to detect the last completion.
- `barrier.cpp:arrive_and_wait()` (line ~35) uses generation counter for reusability. Mixing arrive_and_wait with arrive_and_wait_for on the same barrier is safe.
