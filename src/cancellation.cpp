#include <titanqueue/cancellation.hpp>

namespace titanqueue {

// --- CancellationSource ---

CancellationSource::CancellationSource()
    : state_(std::make_shared<SharedState>()) {}

void CancellationSource::cancel() {
    if (state_->cancelled.exchange(true)) return; // already cancelled

    std::vector<std::function<void()>> cbs;
    {
        std::lock_guard<std::mutex> lock(state_->mtx);
        for (auto& [id, cb] : state_->callbacks) {
            cbs.push_back(cb);
        }
    }
    for (auto& cb : cbs) {
        if (cb) cb();
    }
}

bool CancellationSource::is_cancelled() const {
    return state_->cancelled.load();
}

CancellationToken CancellationSource::token() const {
    return CancellationToken(state_);
}

uint64_t CancellationSource::on_cancel(std::function<void()> callback) {
    uint64_t id = state_->next_id.fetch_add(1);
    {
        std::lock_guard<std::mutex> lock(state_->mtx);
        state_->callbacks.emplace_back(id, std::move(callback));
    }
    // If already cancelled, fire immediately
    if (state_->cancelled.load()) {
        std::lock_guard<std::mutex> lock(state_->mtx);
        for (auto& [cid, cb] : state_->callbacks) {
            if (cid == id && cb) { cb(); break; }
        }
    }
    return id;
}

void CancellationSource::remove_callback(uint64_t id) {
    std::lock_guard<std::mutex> lock(state_->mtx);
    auto& cbs = state_->callbacks;
    cbs.erase(std::remove_if(cbs.begin(), cbs.end(),
        [id](const auto& p) { return p.first == id; }), cbs.end());
}

void CancellationSource::reset() {
    state_->cancelled = false;
    std::lock_guard<std::mutex> lock(state_->mtx);
    state_->callbacks.clear();
}

// --- CancellationToken ---

CancellationToken::CancellationToken(
    std::shared_ptr<CancellationSource::SharedState> state)
    : state_(std::move(state)) {}

bool CancellationToken::is_cancelled() const {
    if (!state_) return false;
    return state_->cancelled.load();
}

void CancellationToken::throw_if_cancelled() const {
    if (is_cancelled()) {
        throw TitanError("Operation cancelled");
    }
}

uint64_t CancellationToken::on_cancel(std::function<void()> callback) {
    if (!state_) return 0;
    uint64_t id = state_->next_id.fetch_add(1);
    {
        std::lock_guard<std::mutex> lock(state_->mtx);
        state_->callbacks.emplace_back(id, std::move(callback));
    }
    if (state_->cancelled.load()) {
        std::lock_guard<std::mutex> lock(state_->mtx);
        for (auto& [cid, cb] : state_->callbacks) {
            if (cid == id && cb) { cb(); break; }
        }
    }
    return id;
}

CancellationToken CancellationToken::none() {
    return CancellationToken();
}

// --- LinkedCancellationSource ---

void LinkedCancellationSource::add(const CancellationToken& token) {
    CancellationSource* src = &own_source_;
    CancellationToken mutable_token = token;
    uint64_t reg_id = mutable_token.on_cancel([src]() {
        src->cancel();
    });
    registrations_.push_back(reg_id);
}

CancellationToken LinkedCancellationSource::token() const {
    return own_source_.token();
}

bool LinkedCancellationSource::is_cancelled() const {
    return own_source_.is_cancelled();
}

} // namespace titanqueue
