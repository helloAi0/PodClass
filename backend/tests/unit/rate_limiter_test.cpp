#include "api/rate_limiter.hpp"

#include <gtest/gtest.h>

using namespace podclass::api;
using namespace std::chrono_literals;

namespace {
struct FakeClock {
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    RateLimiter::Clock fn() {
        return [this] { return now; };
    }
};
}  // namespace

TEST(RateLimiter, AllowsABurstThenRefuses) {
    FakeClock clock;
    RateLimiter limiter(3, 1, clock.fn());
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_TRUE(limiter.allow("a").allowed);
    const auto fourth = limiter.allow("a");
    EXPECT_FALSE(fourth.allowed);
    EXPECT_EQ(fourth.retry_after_seconds, 1);
}

TEST(RateLimiter, RefillsOverTimeAndCapsAtBurst) {
    FakeClock clock;
    RateLimiter limiter(2, 1, clock.fn());
    (void)limiter.allow("a");
    (void)limiter.allow("a");
    EXPECT_FALSE(limiter.allow("a").allowed);
    clock.now += 1s;
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_FALSE(limiter.allow("a").allowed);
    clock.now += 1h;  // a long pause never banks more than `burst`
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_FALSE(limiter.allow("a").allowed);
}

TEST(RateLimiter, ClientsAreIndependent) {
    FakeClock clock;
    RateLimiter limiter(1, 1, clock.fn());
    EXPECT_TRUE(limiter.allow("a").allowed);
    EXPECT_FALSE(limiter.allow("a").allowed);
    EXPECT_TRUE(limiter.allow("b").allowed);
}

TEST(RateLimiter, RetryAfterReflectsSlowRefill) {
    FakeClock clock;
    RateLimiter limiter(1, 0.25, clock.fn());  // one token per 4 s
    (void)limiter.allow("a");
    EXPECT_EQ(limiter.allow("a").retry_after_seconds, 4);
}

TEST(RateLimiter, ZeroSettingsDisableLimiting) {
    RateLimiter limiter(0, 0);
    for (int i = 0; i < 100; ++i) {
        EXPECT_TRUE(limiter.allow("a").allowed);
    }
}
