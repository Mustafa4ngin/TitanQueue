#include <titanqueue/hooks.hpp>
#include <algorithm>

namespace titanqueue {

void HookRegistry::cow_() {
    if (entries_.use_count() > 1) {
        entries_ = std::make_shared<std::vector<Entry>>(*entries_);
    }
}

uint64_t HookRegistry::on(HookEvent event, HookCallback callback) {
    std::lock_guard<std::mutex> lock(mtx_);
    cow_();
    uint64_t id = next_id_++;
    entries_->push_back({id, event, std::move(callback), false});
    return id;
}

uint64_t HookRegistry::on_any(HookCallback callback) {
    std::lock_guard<std::mutex> lock(mtx_);
    cow_();
    uint64_t id = next_id_++;
    entries_->push_back({id, HookEvent::BeforeExecute, std::move(callback), true});
    return id;
}

void HookRegistry::remove(uint64_t id) {
    std::lock_guard<std::mutex> lock(mtx_);
    cow_();
    entries_->erase(
        std::remove_if(entries_->begin(), entries_->end(),
                        [id](const Entry& e) { return e.id == id; }),
        entries_->end());
}

void HookRegistry::clear(HookEvent event) {
    std::lock_guard<std::mutex> lock(mtx_);
    cow_();
    entries_->erase(
        std::remove_if(entries_->begin(), entries_->end(),
                        [event](const Entry& e) {
                            return !e.any_event && e.event == event;
                        }),
        entries_->end());
}

void HookRegistry::clear_all() {
    std::lock_guard<std::mutex> lock(mtx_);
    entries_ = std::make_shared<std::vector<Entry>>();
}

void HookRegistry::fire(HookEvent event, const HookContext& ctx) const {
    // COW snapshot: just copy the shared_ptr (no std::function copies)
    std::shared_ptr<std::vector<Entry>> snapshot;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        snapshot = entries_;
    }
    for (auto& entry : *snapshot) {
        if (entry.any_event && entry.event == event) {
            if (entry.callback) {
                try { entry.callback(ctx); } catch (...) {}
            }
        }
    }
}

size_t HookRegistry::count(HookEvent event) const {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t c = 0;
    for (auto& entry : *entries_) {
        if (entry.any_event || entry.event == event) c++;
    }
    return c;
}

size_t HookRegistry::total_count() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return entries_->size();
}

} // namespace titanqueue
