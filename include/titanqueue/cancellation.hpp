#pragma once
#include "common.hpp"
#include <atomic>
#include <mutex>
#include <memory>
#include <vector>
#include <functional>

namespace titanqueue {

class CancellationToken;

/// Source of cancellation — the owner calls cancel() and all tokens observe it.
/// Follows the .NET CancellationTokenSource pattern.
class CancellationSource {
public:
    CancellationSource();

    /// Request cancellation. All tokens derived from this source see it.
    void cancel();

    /// Check if cancellation has been requested.
    bool is_cancelled() const;

    /// Create a token linked to this source.
    CancellationToken token() const;

    /// Register a callback that fires when cancellation is requested.
    /// Returns a registration id for later removal.
    uint64_t on_cancel(std::function<void()> callback);

    /// Remove a previously registered callback.
    void remove_callback(uint64_t id);

    /// Reset the source to non-cancelled state (for reuse).
    void reset();

private:
    struct SharedState {
        std::atomic<bool> cancelled{false};
        std::mutex mtx;
        std::vector<std::pair<uint64_t, std::function<void()>>> callbacks;
        std::atomic<uint64_t> next_id{1};
    };

    std::shared_ptr<SharedState> state_;
    friend class CancellationToken;
};

/// A lightweight, copyable token that can be checked for cancellation.
/// Tasks receive this and periodically check is_cancelled().
class CancellationToken {
public:
    CancellationToken() = default;

    /// Check if cancellation was requested.
    bool is_cancelled() const;

    /// Throw TitanError if cancelled. Use as a checkpoint in long tasks.
    void throw_if_cancelled() const;

    /// Register a callback. Returns registration id.
    uint64_t on_cancel(std::function<void()> callback);

    /// Create a token that is never cancelled (null token).
    static CancellationToken none();

private:
    explicit CancellationToken(std::shared_ptr<CancellationSource::SharedState> state);
    std::shared_ptr<CancellationSource::SharedState> state_;
    friend class CancellationSource;
};

/// Combines multiple cancellation tokens — cancelled if ANY source is cancelled.
class LinkedCancellationSource {
public:
    LinkedCancellationSource() = default;

    void add(const CancellationToken& token);
    CancellationToken token() const;
    bool is_cancelled() const;

private:
    CancellationSource own_source_;
    std::vector<uint64_t> registrations_;
};

} // namespace titanqueue
