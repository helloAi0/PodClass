#include "jobs/job_pool.hpp"

namespace podclass::jobs {

JobPool::JobPool(std::size_t workers, std::size_t max_queued) : max_queued_(max_queued) {
    if (workers == 0) {
        workers = 1;
    }
    for (std::size_t i = 0; i < workers; ++i) {
        threads_.emplace_back([this] { worker_loop(); });
    }
}

JobPool::~JobPool() {
    shutdown();
}

Result<void> JobPool::submit(const std::string& key, Work work) {
    const std::lock_guard lock(mutex_);
    if (closed_) {
        return Error{ErrorCode::Cancelled, "the server is shutting down"};
    }
    if (live_.count(key) != 0) {
        return Error{ErrorCode::Conflict, "this job is already queued or running"};
    }
    if (queue_.size() >= max_queued_) {
        return Error{ErrorCode::RateLimited, "the server is busy; try again shortly"};
    }
    Item item{key, std::move(work), std::stop_source{}};
    live_.emplace(key, item.stop);
    queue_.push_back(std::move(item));
    wake_.notify_one();
    return ok();
}

bool JobPool::cancel(const std::string& key) {
    const std::lock_guard lock(mutex_);
    const auto it = live_.find(key);
    if (it == live_.end()) {
        return false;
    }
    it->second.request_stop();
    return true;
}

void JobPool::shutdown() {
    std::vector<std::thread> to_join;
    {
        const std::lock_guard lock(mutex_);
        closed_ = true;
        for (auto& [key, stop] : live_) {
            stop.request_stop();
        }
        to_join.swap(threads_);
    }
    wake_.notify_all();
    for (auto& t : to_join) {
        if (t.joinable()) {
            t.join();
        }
    }
}

std::size_t JobPool::queued() const {
    const std::lock_guard lock(mutex_);
    return queue_.size();
}

std::size_t JobPool::running() const {
    const std::lock_guard lock(mutex_);
    return running_;
}

void JobPool::worker_loop() {
    for (;;) {
        Item item;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return closed_ || !queue_.empty(); });
            if (queue_.empty()) {
                return;  // closed and drained
            }
            item = std::move(queue_.front());
            queue_.pop_front();
            ++running_;
        }
        try {
            item.work(item.stop.get_token());
        } catch (...) {
            // A job must never take a worker thread down; it reports its own errors.
        }
        {
            const std::lock_guard lock(mutex_);
            --running_;
            live_.erase(item.key);
        }
    }
}

}  // namespace podclass::jobs
