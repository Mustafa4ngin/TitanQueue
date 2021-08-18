#include <titanqueue/future.hpp>

namespace titanqueue {

void SharedState::set_value(std::any val) {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (state_ != FutureState::Pending) {
            throw TitanError("SharedState already resolved");
        }
        value_ = std::move(val);
        state_ = FutureState::Fulfilled;
    }
    cv_.notify_all();
    fire_callbacks();
}

void SharedState::set_error(std::string err) {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (state_ != FutureState::Pending) {
            throw TitanError("SharedState already resolved");
        }
        error_ = std::move(err);
        state_ = FutureState::Rejected;
    }
    cv_.notify_all();
    fire_callbacks();
}

bool SharedState::is_ready() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return state_ != FutureState::Pending;
}

FutureState SharedState::state() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return state_;
}

const std::any& SharedState::value() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return value_;
}

const std::string& SharedState::error() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return error_;
}

void SharedState::wait() const {
    std::unique_lock<std::mutex> lock(mtx_);
    cv_.wait(lock, [this] { return state_ != FutureState::Pending; });
}

bool SharedState::wait_for(Duration timeout) const {
    std::unique_lock<std::mutex> lock(mtx_);
    return cv_.wait_for(lock, timeout, [this] {
        return state_ != FutureState::Pending;
    });
}

void SharedState::add_callback(std::function<void()> cb) {
    bool ready = false;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (state_ == FutureState::Pending) {
            callbacks_.push_back(std::move(cb));
            return;
        }
        ready = true;
    }
    if (ready) cb();
}

void SharedState::fire_callbacks() {
    std::vector<std::function<void()>> cbs;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (fired_) return;
        fired_ = true;
        cbs = std::move(callbacks_);
    }
    for (auto& cb : cbs) cb();
}

} // namespace titanqueue
