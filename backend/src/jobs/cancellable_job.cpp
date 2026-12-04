#include "jobs/cancellable_job.hpp"

#include <utility>

namespace podclass::jobs {

CancellableJob::CancellableJob(Work work) : state_(std::make_shared<State>()) {
    // The lambda captures its own copy of the shared_ptr (reference count 2),
    // so State stays alive even if this CancellableJob object is moved.
    thread_ = std::jthread([state = state_, work = std::move(work)](std::stop_token token) {
        std::exception_ptr error;
        try {
            work(std::move(token));
        } catch (...) {
            // An exception escaping a thread function calls std::terminate.
            // Capture it instead, and let the owner decide what to do.
            error = std::current_exception();
        }
        {
            const std::lock_guard lock(state->mutex);
            state->done = true;
            state->error = error;
        }
        state->cv.notify_all();
    });
}

bool CancellableJob::request_stop() noexcept {
    return thread_.request_stop();
}

bool CancellableJob::stop_requested() const noexcept {
    return thread_.get_stop_token().stop_requested();
}

bool CancellableJob::done() const {
    if (!state_) {
        return true;  // moved-from: nothing running
    }
    const std::lock_guard lock(state_->mutex);
    return state_->done;
}

bool CancellableJob::wait_for(std::chrono::milliseconds timeout) const {
    if (!state_) {
        return true;
    }
    std::unique_lock lock(state_->mutex);
    return state_->cv.wait_for(lock, timeout, [this] { return state_->done; });
}

std::exception_ptr CancellableJob::error() const {
    if (!state_) {
        return nullptr;
    }
    const std::lock_guard lock(state_->mutex);
    return state_->error;
}

bool interruptible_sleep(std::stop_token token, std::chrono::milliseconds duration) {
    std::mutex mutex;
    std::condition_variable_any cv;
    std::unique_lock lock(mutex);
    // C++20 overload: returns when the predicate is true, the time runs out, or
    // stop is requested on `token` (it registers a std::stop_callback that
    // wakes the wait). Our predicate is always false, so only the timeout or a
    // stop request can end the wait; we then ask the token which one it was.
    (void)cv.wait_for(lock, token, duration, [] { return false; });
    return !token.stop_requested();
}

}  // namespace podclass::jobs
