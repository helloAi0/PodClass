// core_routes.hpp - endpoints that need no other service: health.
#pragma once

#include <chrono>

#include "api/router.hpp"

namespace podclass::api {

// GET /api/v1/health -> {"status":"ok","service":"podclass","build":"...","uptime_seconds":N}
// Used by load balancers, the web app's "server reachable?" check and CI.
void register_core_routes(Router& router, std::chrono::steady_clock::time_point started =
                                              std::chrono::steady_clock::now());

}  // namespace podclass::api
