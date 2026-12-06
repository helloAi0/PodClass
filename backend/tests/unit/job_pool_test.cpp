#include "jobs/job_pool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <latch>
#include <thread>

using namespace podclass;
using namespace std::chrono_literals;

namespace {
template <typename Pred>
bool wait_until(Pred pred, std::chrono::milliseconds limit = 5000ms) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (std::chrono::steady_clock::now() < end) {
        if (pred()) {
            return true;
        }
        std::this_thread::sleep_for(2ms);
    }
    return pred();
}
}  // namespace

TEST(JobPool, RunsSubmittedJobs) {
    jobs::JobPool pool(2, 8);
    std::atomic<int> done{0};
    for (int i = 0; i < 6; ++i) {
        ASSERT_TRUE(pool.submit("job" + std::to_string(i), [&](std::stop_token) { ++done; }));
    }
    EXPECT_TRUE(wait_until([&] { return done == 6; }));
}

TEST(JobPool, NeverRunsMoreThanTheWorkerCount) {
    jobs::JobPool pool(2, 16);
    std::atomic<int> now{0};
    std::atomic<int> peak{0};
    std::atomic<int> done{0};
    for (int i = 0; i < 8; ++i) {
        ASSERT_TRUE(pool.submit("j" + std::to_string(i), [&](std::stop_token) {
            const int n = ++now;
            int p = peak.load();
            while (n > p && !peak.compare_exchange_weak(p, n)) {
            }
            std::this_thread::sleep_for(15ms);
            --now;
            ++done;
        }));
    }
    EXPECT_TRUE(wait_until([&] { return done == 8; }));
    EXPECT_LE(peak.load(), 2);
}

TEST(JobPool, FullQueueIsRefusedAsBusy) {
    jobs::JobPool pool(1, 1);
    std::latch release(1);
    std::atomic<bool> started{false};
    ASSERT_TRUE(pool.submit("running", [&](std::stop_token) {
        started = true;
        release.wait();
    }));
    ASSERT_TRUE(wait_until([&] { return started.load(); }));
    ASSERT_TRUE(pool.submit("queued", [](std::stop_token) {}));  // fills the queue
    const auto refused = pool.submit("third", [](std::stop_token) {});
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().code, ErrorCode::RateLimited);
    EXPECT_EQ(pool.queued(), 1U);
    release.count_down();
}

TEST(JobPool, DuplicateKeysConflictUntilTheJobEnds) {
    jobs::JobPool pool(1, 4);
    std::latch release(1);
    ASSERT_TRUE(pool.submit("same", [&](std::stop_token) { release.wait(); }));
    EXPECT_EQ(pool.submit("same", [](std::stop_token) {}).error().code, ErrorCode::Conflict);
    release.count_down();
    ASSERT_TRUE(
        wait_until([&] { return pool.submit("same", [](std::stop_token) {}).has_value(); }));
}

TEST(JobPool, CancelStopsARunningJob) {
    jobs::JobPool pool(1, 4);
    std::atomic<bool> started{false};
    std::atomic<bool> saw_stop{false};
    ASSERT_TRUE(pool.submit("long", [&](std::stop_token token) {
        started = true;
        while (!token.stop_requested()) {
            std::this_thread::sleep_for(1ms);
        }
        saw_stop = true;
    }));
    ASSERT_TRUE(wait_until([&] { return started.load(); }));
    EXPECT_TRUE(pool.cancel("long"));
    EXPECT_TRUE(wait_until([&] { return saw_stop.load(); }));
    EXPECT_TRUE(wait_until([&] { return !pool.cancel("long"); }));  // gone after it ends
}

TEST(JobPool, CancelWhileQueuedGivesTheJobAStoppedToken) {
    jobs::JobPool pool(1, 4);
    std::latch release(1);
    std::atomic<bool> started{false};
    ASSERT_TRUE(pool.submit("blocker", [&](std::stop_token) {
        started = true;
        release.wait();
    }));
    ASSERT_TRUE(wait_until([&] { return started.load(); }));
    std::atomic<int> stopped_at_start{-1};
    ASSERT_TRUE(
        pool.submit("waiting", [&](std::stop_token t) { stopped_at_start = t.stop_requested(); }));
    EXPECT_TRUE(pool.cancel("waiting"));
    release.count_down();
    EXPECT_TRUE(wait_until([&] { return stopped_at_start.load() != -1; }));
    EXPECT_EQ(stopped_at_start.load(), 1);
    EXPECT_FALSE(pool.cancel("never-existed"));
}

TEST(JobPool, ThrowingJobDoesNotKillTheWorker) {
    jobs::JobPool pool(1, 4);
    ASSERT_TRUE(pool.submit("bad", [](std::stop_token) { throw std::runtime_error("x"); }));
    std::atomic<bool> ran{false};
    ASSERT_TRUE(wait_until([&] {
        return pool
            .submit("good-" +
                        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()),
                    [&](std::stop_token) { ran = true; })
            .has_value();
    }));
    EXPECT_TRUE(wait_until([&] { return ran.load(); }));
}

TEST(JobPool, ShutdownLetsQueuedJobsSeeStopAndRefusesNewWork) {
    std::atomic<int> saw_stop{0};
    {
        jobs::JobPool pool(1, 8);
        std::latch release(1);
        std::atomic<bool> started{false};
        ASSERT_TRUE(pool.submit("first", [&](std::stop_token t) {
            started = true;
            while (!t.stop_requested()) {
                std::this_thread::sleep_for(1ms);
            }
            ++saw_stop;
        }));
        ASSERT_TRUE(wait_until([&] { return started.load(); }));
        for (int i = 0; i < 3; ++i) {
            ASSERT_TRUE(pool.submit("q" + std::to_string(i), [&](std::stop_token t) {
                if (t.stop_requested()) {
                    ++saw_stop;
                }
            }));
        }
        pool.shutdown();
        EXPECT_EQ(pool.submit("late", [](std::stop_token) {}).error().code, ErrorCode::Cancelled);
        pool.shutdown();  // idempotent
    }
    EXPECT_EQ(saw_stop.load(), 4);
}
