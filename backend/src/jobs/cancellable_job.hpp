// cancellable_job.hpp - run work on a background thread that can be stopped.
//
// This is the seed of PodClass's interrupt handling (Phase 5): when a student
// interrupts, the server calls request_stop() on the job generating the next
// segments, and the work notices at its next check of the stop_token.
//
// C++20 pieces used:
//   std::jthread      - a thread that requests stop and *joins* in its
//                       destructor (std::thread would call std::terminate)
//   std::stop_token   - a read-only "has someone asked me to stop?" flag
//   std::condition_variable_any::wait_for(lock, token, ...) - a wait that also
//                       wakes up immediately when stop is requested
#pragma once

#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>

namespace podclass::jobs {

class CancellableJob {
public:
    using Work = std::function<void(std::stop_token)>;

    // Starts `work` on a new thread immediately.
    explicit CancellableJob(Work work);

    // Destructor: std::jthread requests stop, then joins. Never leaks a thread.
    ~CancellableJob() = default;

    // Move-only: a running thread can't be copied, but ownership can move.
    // Moves are safe because the thread shares State through a shared_ptr.
    CancellableJob(CancellableJob&&) noexcept = default;
    CancellableJob& operator=(CancellableJob&&) noexcept = default;
    CancellableJob(const CancellableJob&) = delete;
    CancellableJob& operator=(const CancellableJob&) = delete;

    // Ask the work to stop. Cooperative: the work must check its token.
    // Returns false if stop was already requested or there is no thread.
    bool request_stop() noexcept;
    [[nodiscard]] bool stop_requested() const noexcept;

    // True once the work function has returned (normally, by stopping, or by
    // throwing).
    [[nodiscard]] bool done() const;

    // Waits up to `timeout` for the work to finish. Returns done().
    bool wait_for(std::chrono::milliseconds timeout) const;

    // If the work threw, the exception (to rethrow or log); otherwise null.
    [[nodiscard]] std::exception_ptr error() const;

private:
    struct State {
        mutable std::mutex mutex;
        mutable std::condition_variable cv;
        bool done = false;
        std::exception_ptr error;
    };

    // Shared with the worker thread, so it outlives whichever side ends last.
    std::shared_ptr<State> state_;
    // Declared last => destroyed first: the thread is joined before state_
    // (our reference to State) is released.
    std::jthread thread_;
};

// Sleeps for `duration` unless stop is requested first.
// Returns true if the full duration elapsed, false if woken by a stop request.
// Used for provider retry back-off that must react to interrupts instantly.
bool interruptible_sleep(std::stop_token token, std::chrono::milliseconds duration);

}  // namespace podclass::jobs
