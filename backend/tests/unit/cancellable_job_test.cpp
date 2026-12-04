#include "jobs/cancellable_job.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {

using namespace std::chrono_literals;
using podclass::jobs::CancellableJob;
using podclass::jobs::interruptible_sleep;

// Generous timeouts: CI machines can be slow. The tests check *behaviour*
// (it stopped, it finished), not exact timing.
constexpr auto kFinishTimeout = 5s;

TEST(CancellableJob, RunsWorkToCompletion) {
    auto counter = std::make_shared<std::atomic<int>>(0);
    CancellableJob job([counter](std::stop_token) {
        for (int i = 0; i < 100; ++i) {
            counter->fetch_add(1);
        }
    });
    ASSERT_TRUE(
        job.wait_for(std::chrono::duration_cast<std::chrono::milliseconds>(kFinishTimeout)));
    EXPECT_TRUE(job.done());
    EXPECT_EQ(counter->load(), 100);
    EXPECT_EQ(job.error(), nullptr);
}

TEST(CancellableJob, RequestStopEndsALongRunningLoopEarly) {
    auto segments_generated = std::make_shared<std::atomic<int>>(0);
    // Simulates generating lesson segments until told to stop.
    CancellableJob job([segments_generated](std::stop_token token) {
        while (!token.stop_requested()) {
            segments_generated->fetch_add(1);
            std::this_thread::sleep_for(1ms);
        }
    });
    std::this_thread::sleep_for(20ms);
    EXPECT_FALSE(job.done());

    const auto start = std::chrono::steady_clock::now();
    EXPECT_TRUE(job.request_stop());
    EXPECT_TRUE(job.stop_requested());
    ASSERT_TRUE(
        job.wait_for(std::chrono::duration_cast<std::chrono::milliseconds>(kFinishTimeout)));
    EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);  // reacts quickly
    EXPECT_GT(segments_generated->load(), 0);
}

TEST(CancellableJob, SecondStopRequestReturnsFalse) {
    CancellableJob job([](std::stop_token token) {
        while (!token.stop_requested()) {
            std::this_thread::sleep_for(1ms);
        }
    });
    EXPECT_TRUE(job.request_stop());
    EXPECT_FALSE(job.request_stop());
}

TEST(CancellableJob, DestructorStopsAndJoinsTheThread) {
    auto finished = std::make_shared<std::atomic<bool>>(false);
    {
        CancellableJob job([finished](std::stop_token token) {
            while (!token.stop_requested()) {
                std::this_thread::sleep_for(1ms);
            }
            finished->store(true);
        });
    }  // ~jthread: request_stop() + join()
    EXPECT_TRUE(finished->load());  // the thread really ended before we got here
}

TEST(CancellableJob, MovingTransfersOwnershipOfTheRunningThread) {
    CancellableJob original([](std::stop_token token) {
        while (!token.stop_requested()) {
            std::this_thread::sleep_for(1ms);
        }
    });
    CancellableJob moved = std::move(original);  // move constructor, no copy

    EXPECT_TRUE(original.done());  // NOLINT(bugprone-use-after-move): moved-from is empty
    EXPECT_FALSE(moved.done());
    moved.request_stop();
    EXPECT_TRUE(
        moved.wait_for(std::chrono::duration_cast<std::chrono::milliseconds>(kFinishTimeout)));
}

TEST(CancellableJob, ExceptionInWorkIsCapturedNotFatal) {
    CancellableJob job([](std::stop_token) { throw std::runtime_error("LLM returned HTTP 503"); });
    ASSERT_TRUE(
        job.wait_for(std::chrono::duration_cast<std::chrono::milliseconds>(kFinishTimeout)));
    ASSERT_NE(job.error(), nullptr);
    EXPECT_THROW(std::rethrow_exception(job.error()), std::runtime_error);
}

TEST(InterruptibleSleep, SleepsFullDurationWithoutStop) {
    std::stop_source source;
    const auto start = std::chrono::steady_clock::now();
    EXPECT_TRUE(interruptible_sleep(source.get_token(), 30ms));
    EXPECT_GE(std::chrono::steady_clock::now() - start, 30ms);
}

TEST(InterruptibleSleep, WakesImmediatelyOnStopRequest) {
    auto woke_early = std::make_shared<std::atomic<bool>>(false);
    CancellableJob job([woke_early](std::stop_token token) {
        // Would sleep 60 s (e.g. provider retry back-off) without the stop.
        woke_early->store(!interruptible_sleep(token, 60s));
    });
    std::this_thread::sleep_for(20ms);
    const auto start = std::chrono::steady_clock::now();
    job.request_stop();
    ASSERT_TRUE(
        job.wait_for(std::chrono::duration_cast<std::chrono::milliseconds>(kFinishTimeout)));
    EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
    EXPECT_TRUE(woke_early->load());
}

}  // namespace
