#include "api/rate_limiter.hpp"

#include <algorithm>
#include <cmath>

namespace podclass::api {

RateLimiter::RateLimiter(double burst, double per_second, Clock clock)
    : burst_(burst), per_second_(per_second), clock_(std::move(clock)) {}

RateLimitDecision RateLimiter::allow(const std::string& key) {
    if (burst_ <= 0.0 || per_second_ <= 0.0) {
        return {};
    }
    const auto now = clock_();
    const std::lock_guard lock(mutex_);

    // Bound memory: when too many clients are tracked, forget buckets that
    // have fully refilled (they behave exactly like new ones).
    if (buckets_.size() >= kMaxKeys) {
        for (auto it = buckets_.begin(); it != buckets_.end();) {
            const double elapsed = std::chrono::duration<double>(now - it->second.last).count();
            it = (it->second.tokens + elapsed * per_second_ >= burst_) ? buckets_.erase(it)
                                                                       : std::next(it);
        }
    }

    auto [it, inserted] = buckets_.try_emplace(key, Bucket{burst_, now});
    Bucket& b = it->second;
    if (!inserted) {
        const double elapsed = std::chrono::duration<double>(now - b.last).count();
        b.tokens = std::min(burst_, b.tokens + std::max(0.0, elapsed) * per_second_);
        b.last = now;
    }
    if (b.tokens >= 1.0) {
        b.tokens -= 1.0;
        return {};
    }
    const double wait = (1.0 - b.tokens) / per_second_;
    return {false, std::max(1, static_cast<int>(std::ceil(wait)))};
}

}  // namespace podclass::api
