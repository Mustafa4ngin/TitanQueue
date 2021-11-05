#include <titanqueue/drain.hpp>

namespace titanqueue {

DrainController::DrainController() = default;

void DrainController::begin_drain() {
    DrainState expected = DrainState::Running;
    if (state_.compare_exchange_strong(expected, DrainState::Draining)) {
        drain_start_ = Clock::now();
        if (in_flight_.load() == 0) {
            state_ = DrainState::Drained;
            check_drain_complete();
        }
    }
}

bool DrainController::drain_for(Duration timeout) {
    begin_drain();
    std::unique_lock<std::mutex> lock(mtx_);
    return cv_.wait_for(lock, timeout, [this] {
        return state_.load() == DrainState::Drained;
    });
}

void DrainController::wait_drained() {
    std::unique_lock<std::mutex> lock(mtx_);
    cv_.wait(lock, [this] {
        return state_.load() == DrainState::Drained;
    });
}

void DrainController::cancel_drain() {
    state_ = DrainState::Running;
    cv_.notify_all();
}

bool DrainController::is_draining() const {
    return state_.load() == DrainState::Draining;
}

bool DrainController::is_drained() const {
    return state_.load() == DrainState::Drained;
}

bool DrainController::accepts_new_tasks() const {
    return state_.load() == DrainState::Running;
}

DrainController::DrainState DrainController::state() const {
    return state_.load();
}

void DrainController::task_started() {
    in_flight_.fetch_add(1);
}

void DrainController::task_finished() {
    auto prev = in_flight_.fetch_sub(1);
    auto current_state = state_.load();

    // Fast path: not draining — skip all lock acquisitions
    if (current_state != DrainState::Draining) return;

    if (prev == 1) {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            stats_.drain_duration = Clock::now() - drain_start_;
        }
        state_ = DrainState::Drained;
        check_drain_complete();
        cv_.notify_all();
    } else {
        std::lock_guard<std::mutex> lock(mtx_);
        stats_.tasks_completed_during_drain++;
    }
}

size_t DrainController::in_flight_count() const {
    return in_flight_.load();
}

void DrainController::on_drain_complete(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(mtx_);
    callbacks_.push_back(std::move(callback));
}

DrainController::DrainStats DrainController::stats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

void DrainController::check_drain_complete() {
    std::vector<std::function<void()>> cbs;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        cbs = callbacks_;
    }
    for (auto& cb : cbs) {
        if (cb) { try { cb(); } catch (...) {} }
    }
}

} // namespace titanqueue
