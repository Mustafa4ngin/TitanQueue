#include <titanqueue/resource.hpp>
#include <stdexcept>

namespace titanqueue {

// --- Semaphore ---

void Semaphore::acquire() {
    std::unique_lock<std::mutex> lock(mtx_);
    cv_.wait(lock, [this] { return count_ > 0; });
    --count_;
}

bool Semaphore::try_acquire() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (count_ > 0) {
        --count_;
        return true;
    }
    return false;
}

bool Semaphore::try_acquire_for(Duration timeout) {
    std::unique_lock<std::mutex> lock(mtx_);
    if (!cv_.wait_for(lock, timeout, [this] { return count_ > 0; }))
        return false;
    --count_;
    return true;
}

void Semaphore::release() {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        ++count_;
    }
    cv_.notify_one();
}

int Semaphore::available() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return count_;
}

// --- ResourceLimiter ---

void ResourceLimiter::register_resource(const std::string& name, int max_concurrent) {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    if (resources_.count(name))
        throw TitanError("Resource already registered: " + name);
    auto data = std::make_unique<ResourceData>();
    data->sem = std::make_unique<Semaphore>(max_concurrent);
    data->name = name;
    resources_[name] = std::move(data);
}

bool ResourceLimiter::has_resource(const std::string& name) const {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    return resources_.count(name) > 0;
}

void ResourceLimiter::acquire(const std::string& name) {
    auto& res = get_resource(name);
    res.waits.fetch_add(1);
    res.sem->acquire();
    res.acquisitions.fetch_add(1);
}

bool ResourceLimiter::try_acquire(const std::string& name) {
    auto& res = get_resource(name);
    if (res.sem->try_acquire()) {
        res.acquisitions.fetch_add(1);
        return true;
    }
    return false;
}

bool ResourceLimiter::try_acquire_for(const std::string& name, Duration timeout) {
    auto& res = get_resource(name);
    res.waits.fetch_add(1);
    if (res.sem->try_acquire_for(timeout)) {
        res.acquisitions.fetch_add(1);
        return true;
    }
    res.timeouts.fetch_add(1);
    return false;
}

void ResourceLimiter::release(const std::string& name) {
    auto& res = get_resource(name);
    res.sem->release();
}

int ResourceLimiter::available(const std::string& name) const {
    return get_resource(name).sem->available();
}

int ResourceLimiter::limit(const std::string& name) const {
    return get_resource(name).sem->initial_count();
}

ResourceLimiter::ResourceStats ResourceLimiter::resource_stats(
    const std::string& name) const {
    auto& res = get_resource(name);
    return {res.name, res.sem->initial_count(), res.sem->available(),
            res.acquisitions.load(), res.waits.load(), res.timeouts.load()};
}

std::vector<ResourceLimiter::ResourceStats> ResourceLimiter::all_stats() const {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    std::vector<ResourceStats> result;
    for (auto& [name, data] : resources_) {
        result.push_back({data->name, data->sem->initial_count(),
                         data->sem->available(), data->acquisitions.load(),
                         data->waits.load(), data->timeouts.load()});
    }
    return result;
}

size_t ResourceLimiter::resource_count() const {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    return resources_.size();
}

void ResourceLimiter::unregister_resource(const std::string& name) {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    resources_.erase(name);
}

ResourceLimiter::ResourceData& ResourceLimiter::get_resource(
    const std::string& name) {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    auto it = resources_.find(name);
    if (it == resources_.end())
        throw TitanError("Resource not registered: " + name);
    return *it->second;
}

const ResourceLimiter::ResourceData& ResourceLimiter::get_resource(
    const std::string& name) const {
    std::lock_guard<std::mutex> lock(reg_mtx_);
    auto it = resources_.find(name);
    if (it == resources_.end())
        throw TitanError("Resource not registered: " + name);
    return *it->second;
}

} // namespace titanqueue
