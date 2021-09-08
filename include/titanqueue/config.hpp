#pragma once
#include <cstddef>

namespace titanqueue {
namespace defaults {

constexpr size_t DEFAULT_THREAD_COUNT = 4;
constexpr size_t DEFAULT_CACHE_SIZE = 1024;
constexpr int DEFAULT_MAX_RETRIES = 3;
constexpr int DEFAULT_RETRY_DELAY_MS = 100;
constexpr int DEFAULT_MAX_RETRY_DELAY_MS = 30000;
constexpr double DEFAULT_RETRY_MULTIPLIER = 2.0;
constexpr size_t DEFAULT_QUEUE_CAPACITY = 4096;
constexpr int DEFAULT_WORKER_IDLE_TIMEOUT_MS = 1;

} // namespace defaults
} // namespace titanqueue
