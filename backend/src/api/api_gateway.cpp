#include "api/api_gateway.hpp"

#include <algorithm>
#include <cctype>
#include <exception>

namespace podclass::api {
namespace {

std::string media_type(const std::string& content_type) {
    std::string out = content_type.substr(0, content_type.find(';'));
    out.erase(std::remove_if(out.begin(), out.end(),
                             [](unsigned char c) { return std::isspace(c) != 0; }),
              out.end());
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

void add_security_headers(ApiResponse& r, const std::string& request_id) {
    r.headers.emplace_back("X-Request-Id", request_id);
    r.headers.emplace_back("X-Content-Type-Options", "nosniff");
    if (r.content_type == "application/json") {
        r.headers.emplace_back("Cache-Control", "no-store");
    }
}

}  // namespace

ApiGateway::ApiGateway(Router router, GatewayOptions options, RateLimiter::Clock clock)
    : router_(std::move(router)),
      options_(options),
      transport_limit_(std::max(options.max_body_bytes, router_.largest_body_limit())),
      limiter_(options.rate_burst, options.rate_per_second, std::move(clock)) {}

ApiResponse ApiGateway::handle(ApiRequest request) {
    ApiResponse response;
    try {
        if (const auto decision = limiter_.allow(request.client_ip); !decision.allowed) {
            response = error_response(429, "rate_limited",
                                      "too many requests; slow down and retry shortly", true,
                                      request.request_id);
            response.headers.emplace_back("Retry-After",
                                          std::to_string(decision.retry_after_seconds));
        } else if (request.body.size() > transport_limit_) {
            response = error_response(413, "payload_too_large",
                                      "the request body is larger than " +
                                          std::to_string(options_.max_body_bytes) + " bytes",
                                      false, request.request_id);
        } else {
            auto lookup = router_.find(request.method, request.path);
            if (lookup.kind == Lookup::Kind::NotFound) {
                response =
                    error_response(404, "not_found", "no such endpoint", false, request.request_id);
            } else if (lookup.kind == Lookup::Kind::MethodNotAllowed) {
                response = error_response(405, "method_not_allowed",
                                          "this endpoint does not accept that method", false,
                                          request.request_id);
                std::string allow;
                for (const auto m : lookup.allowed) {
                    allow += (allow.empty() ? "" : ", ");
                    allow += to_string(m);
                }
                response.headers.emplace_back("Allow", allow);
            } else if (const auto limit = lookup.route->max_body_bytes != 0 ? lookup.route->max_body_bytes
                                                                            : options_.max_body_bytes;
                       request.body.size() > limit) {
                response = error_response(413, "payload_too_large",
                                          "the request body is larger than " + std::to_string(limit) + " bytes",
                                          false, request.request_id);
            } else {
                const auto& accepted = lookup.route->content_types;
                const auto type = media_type(request.header("content-type"));
                if (!request.body.empty() &&
                    std::find(accepted.begin(), accepted.end(), type) == accepted.end()) {
                    response = error_response(415, "unsupported_media_type",
                                              "send the body as " + accepted.front(), false,
                                              request.request_id);
                } else {
                    request.path_params = std::move(lookup.params);
                    response = lookup.route->handler(request);
                }
            }
        }
    } catch (const std::exception&) {
        // Never leak what() to the client: it can contain paths or provider text.
        response =
            error_response(500, "internal", "unexpected server error", false, request.request_id);
    } catch (...) {
        response =
            error_response(500, "internal", "unexpected server error", false, request.request_id);
    }
    add_security_headers(response, request.request_id);
    return response;
}

}  // namespace podclass::api
