#include "api/core_routes.hpp"

#include "config/build_info.hpp"

namespace podclass::api {

void register_core_routes(Router& router, std::chrono::steady_clock::time_point started) {
    router.add(Route{Method::Get, "/api/v1/health", [started](const ApiRequest&) {
                         const auto up = std::chrono::duration_cast<std::chrono::seconds>(
                                             std::chrono::steady_clock::now() - started)
                                             .count();
                         return json_response(200, {{"status", "ok"},
                                                    {"service", "podclass"},
                                                    {"build", build_summary()},
                                                    {"uptime_seconds", up}});
                     }});
}

}  // namespace podclass::api
