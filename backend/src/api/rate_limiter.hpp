// rate_limiter.hpp - token bucket per client key (OWASP LLM10: unbounded
// consumption; the free LLM quota is the scarcest resource).
#pragma once

#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace podclass::api {

struct RateLimitDecision {
    bool allowed = true;
    int retry_after_seconds = 0;  // when !allowed: whole seconds until a token exists
};

class RateLimiter {
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    // `burst` requests are allowed at once; `per_second` tokens refill steadily.
    // per_second <= 0 or burst <= 0 disables limiting. `clock` is injectable so
    // tests need no sleeping.
    RateLimiter(
        double burst, double per_second,
        Clock clock = [] { return std::chrono::steady_clock::now(); });

    [[nodiscard]] RateLimitDecision allow(const std::string& key);

private:
    struct Bucket {
        double tokens;
        std::chrono::steady_clock::time_point last;
    };
    static constexpr std::size_t kMaxKeys = 10000;

    double burst_;
    double per_second_;
    Clock clock_;
    std::mutex mutex_;
    std::unordered_map<std::string, Bucket> buckets_;
};

}  // namespace podclass::api
