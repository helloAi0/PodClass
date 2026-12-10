// api_gateway.hpp - the policy layer in front of every handler (the "API
// Gateway" of ARCHITECTURE.md): rate limit, routing (404/405), body media type
// (415), body size (413 as a second line of defence), exceptions -> 500, and
// the security headers. Pure C++: no sockets, fully unit-testable.
#pragma once

#include <cstddef>
#include <memory>

#include "api/api_types.hpp"
#include "api/rate_limiter.hpp"
#include "api/router.hpp"

namespace podclass::api {

struct GatewayOptions {
    std::size_t max_body_bytes = 1U << 20;  // 1 MiB; 20,000 Hindi characters are ~60 KB
    double rate_burst = 30;                 // requests allowed at once, per client IP
    double rate_per_second = 5;             // steady refill
};

class ApiGateway {
public:
    ApiGateway(
        Router router, GatewayOptions options,
        RateLimiter::Clock clock = [] { return std::chrono::steady_clock::now(); });

    [[nodiscard]] ApiResponse handle(ApiRequest request);

    [[nodiscard]] const GatewayOptions& options() const noexcept { return options_; }
    // What the transport must accept before routing: the default or the biggest per-route limit.
    [[nodiscard]] std::size_t transport_body_limit() const noexcept { return transport_limit_; }

private:
    Router router_;
    GatewayOptions options_;
    std::size_t transport_limit_;
    RateLimiter limiter_;
};

}  // namespace podclass::api
