#pragma once
#include "common.hpp"
#include <mutex>
#include <condition_variable>
#include <functional>
#include <memory>
#include <any>
#include <vector>
#include <atomic>
#include <optional>

namespace titanqueue {

enum class FutureState : uint8_t {
    Pending,
    Fulfilled,
    Rejected
};

class SharedState {
public:
    SharedState() = default;

    void set_value(std::any val);
    void set_error(std::string err);

    bool is_ready() const;
    FutureState state() const;
    const std::any& value() const;
    const std::string& error() const;

    void wait() const;
    bool wait_for(Duration timeout) const;

    void add_callback(std::function<void()> cb);

private:
    mutable std::mutex mtx_;
    mutable std::condition_variable cv_;
    FutureState state_ = FutureState::Pending;
    std::any value_;
    std::string error_;
    std::vector<std::function<void()>> callbacks_;
    bool fired_ = false;

    void fire_callbacks();
};

template <typename T>
class TitanFuture;

template <typename T>
class TitanPromise {
public:
    TitanPromise() : state_(std::make_shared<SharedState>()) {}

    void set_value(T val) {
        state_->set_value(std::any(std::move(val)));
    }

    void set_error(const std::string& err) {
        state_->set_error(err);
    }

    TitanFuture<T> get_future() const;

    std::shared_ptr<SharedState> shared_state() const { return state_; }

private:
    std::shared_ptr<SharedState> state_;
};

template <>
class TitanPromise<void> {
public:
    TitanPromise() : state_(std::make_shared<SharedState>()) {}

    void set_value() {
        state_->set_value(std::any{});
    }

    void set_error(const std::string& err) {
        state_->set_error(err);
    }

    TitanFuture<void> get_future() const;

    std::shared_ptr<SharedState> shared_state() const { return state_; }

private:
    std::shared_ptr<SharedState> state_;
};

template <typename T>
class TitanFuture {
public:
    explicit TitanFuture(std::shared_ptr<SharedState> state)
        : state_(std::move(state)) {}

    bool is_ready() const { return state_->is_ready(); }
    FutureState state() const { return state_->state(); }

    T get() const {
        state_->wait();
        if (state_->state() == FutureState::Rejected)
            throw TitanError("Future rejected: " + state_->error());
        return std::any_cast<T>(state_->value());
    }

    std::optional<T> try_get() const {
        if (!state_->is_ready()) return std::nullopt;
        if (state_->state() == FutureState::Rejected) return std::nullopt;
        return std::any_cast<T>(state_->value());
    }

    void wait() const { state_->wait(); }

    bool wait_for(Duration timeout) const {
        return state_->wait_for(timeout);
    }

    template <typename F>
    auto then(F&& fn) -> TitanFuture<decltype(fn(std::declval<T>()))> {
        using U = decltype(fn(std::declval<T>()));
        auto promise = std::make_shared<TitanPromise<U>>();
        auto future = promise->get_future();
        auto captured_fn = std::make_shared<std::decay_t<F>>(std::forward<F>(fn));
        auto captured_state = state_;

        state_->add_callback([promise, captured_fn, captured_state]() {
            if (captured_state->state() == FutureState::Rejected) {
                promise->set_error(captured_state->error());
                return;
            }
            try {
                T val = std::any_cast<T>(captured_state->value());
                if constexpr (std::is_void_v<U>) {
                    (*captured_fn)(std::move(val));
                    promise->set_value();
                } else {
                    promise->set_value((*captured_fn)(std::move(val)));
                }
            } catch (const std::exception& e) {
                promise->set_error(e.what());
            }
        });

        return future;
    }

    template <typename F>
    TitanFuture<T> on_error(F&& fn) {
        auto promise = std::make_shared<TitanPromise<T>>();
        auto future = promise->get_future();
        auto captured_fn = std::make_shared<std::decay_t<F>>(std::forward<F>(fn));
        auto captured_state = state_;

        state_->add_callback([promise, captured_fn, captured_state]() {
            if (captured_state->state() == FutureState::Fulfilled) {
                promise->set_value(std::any_cast<T>(captured_state->value()));
                return;
            }
            try {
                promise->set_value((*captured_fn)(captured_state->error()));
            } catch (const std::exception& e) {
                promise->set_error(e.what());
            }
        });

        return future;
    }

    bool is_fulfilled() const { return state_->state() == FutureState::Fulfilled; }
    bool is_rejected() const { return state_->state() == FutureState::Rejected; }

    std::shared_ptr<SharedState> shared_state() const { return state_; }

private:
    std::shared_ptr<SharedState> state_;
};

template <>
class TitanFuture<void> {
public:
    explicit TitanFuture(std::shared_ptr<SharedState> state)
        : state_(std::move(state)) {}

    bool is_ready() const { return state_->is_ready(); }
    FutureState state() const { return state_->state(); }

    void get() const {
        state_->wait();
        if (state_->state() == FutureState::Rejected)
            throw TitanError("Future rejected: " + state_->error());
    }

    void wait() const { state_->wait(); }

    bool wait_for(Duration timeout) const {
        return state_->wait_for(timeout);
    }

    template <typename F>
    auto then(F&& fn) -> TitanFuture<decltype(fn())> {
        using U = decltype(fn());
        auto promise = std::make_shared<TitanPromise<U>>();
        auto future = promise->get_future();
        auto captured_fn = std::make_shared<std::decay_t<F>>(std::forward<F>(fn));
        auto captured_state = state_;

        state_->add_callback([promise, captured_fn, captured_state]() {
            if (captured_state->state() == FutureState::Rejected) {
                promise->set_error(captured_state->error());
                return;
            }
            try {
                if constexpr (std::is_void_v<U>) {
                    (*captured_fn)();
                    promise->set_value();
                } else {
                    promise->set_value((*captured_fn)());
                }
            } catch (const std::exception& e) {
                promise->set_error(e.what());
            }
        });

        return future;
    }

    std::shared_ptr<SharedState> shared_state() const { return state_; }

private:
    std::shared_ptr<SharedState> state_;
};

template <typename T>
TitanFuture<T> TitanPromise<T>::get_future() const {
    return TitanFuture<T>(state_);
}

inline TitanFuture<void> TitanPromise<void>::get_future() const {
    return TitanFuture<void>(state_);
}

// Combinators
template <typename T>
TitanFuture<std::vector<T>> when_all(std::vector<TitanFuture<T>>& futures) {
    // Single shared struct instead of 5 separate shared_ptr allocations
    struct WhenAllState {
        TitanPromise<std::vector<T>> promise;
        std::atomic<size_t> counter;
        std::vector<T> results;
        std::atomic<bool> has_error{false};
        std::string error_msg;
        std::mutex mtx;

        explicit WhenAllState(size_t n) : counter(n), results(n) {}
    };

    if (futures.empty()) {
        TitanPromise<std::vector<T>> p;
        p.set_value({});
        return p.get_future();
    }

    auto state_ptr = std::make_shared<WhenAllState>(futures.size());
    auto future = state_ptr->promise.get_future();

    for (size_t i = 0; i < futures.size(); ++i) {
        futures[i].shared_state()->add_callback(
            [state_ptr, i, fstate = futures[i].shared_state()]() {
                if (fstate->state() == FutureState::Rejected) {
                    bool expected = false;
                    if (state_ptr->has_error.compare_exchange_strong(expected, true)) {
                        std::lock_guard<std::mutex> lock(state_ptr->mtx);
                        state_ptr->error_msg = fstate->error();
                    }
                } else {
                    state_ptr->results[i] = std::any_cast<T>(fstate->value());
                }
                if (state_ptr->counter.fetch_sub(1) == 1) {
                    if (state_ptr->has_error.load()) {
                        std::lock_guard<std::mutex> lock(state_ptr->mtx);
                        state_ptr->promise.set_error(state_ptr->error_msg);
                    } else {
                        state_ptr->promise.set_value(std::move(state_ptr->results));
                    }
                }
            });
    }

    return future;
}

template <typename T>
TitanFuture<T> when_any(std::vector<TitanFuture<T>>& futures) {
    auto promise = std::make_shared<TitanPromise<T>>();
    auto done = std::make_shared<std::atomic<bool>>(false);

    if (futures.empty()) {
        promise->set_error("when_any called with empty futures");
        return promise->get_future();
    }

    for (auto& f : futures) {
        f.shared_state()->add_callback(
            [promise, done, state = f.shared_state()]() {
                bool expected = false;
                if (done->compare_exchange_strong(expected, true)) {
                    if (state->state() == FutureState::Fulfilled) {
                        promise->set_value(std::any_cast<T>(state->value()));
                    } else {
                        promise->set_error(state->error());
                    }
                }
            });
    }

    return promise->get_future();
}

} // namespace titanqueue
