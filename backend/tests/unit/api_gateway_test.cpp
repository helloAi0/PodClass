#include "api/api_gateway.hpp"

#include <gtest/gtest.h>

#include "api/core_routes.hpp"
#include "domain/error.hpp"

using namespace podclass;
using namespace podclass::api;

namespace {

ApiGateway make_gateway(GatewayOptions options = {}) {
    Router router;
    register_core_routes(router);
    router.add({Method::Post, "/api/v1/echo",
                [](const ApiRequest& r) { return json_response(200, {{"len", r.body.size()}}); }});
    router.add({Method::Get, "/api/v1/boom", [](const ApiRequest&) -> ApiResponse {
                    throw std::runtime_error("secret path C:\\keys");
                }});
    router.add({Method::Get, "/api/v1/fail/{code}", [](const ApiRequest& r) {
                    const auto c = r.path_params.at("code");
                    return error_response(
                        Error{c == "limit" ? ErrorCode::RateLimited : ErrorCode::NotFound, "msg"},
                        r.request_id);
                }});
    return ApiGateway(std::move(router), options);
}

ApiRequest get(const std::string& path, const std::string& ip = "1.1.1.1") {
    ApiRequest r;
    r.method = Method::Get;
    r.path = path;
    r.client_ip = ip;
    r.request_id = "req_test";
    return r;
}

ApiRequest post(const std::string& path, std::string body, const std::string& type) {
    ApiRequest r = get(path);
    r.method = Method::Post;
    r.body = std::move(body);
    if (!type.empty()) {
        r.headers["content-type"] = type;
    }
    return r;
}

std::string header(const ApiResponse& r, const std::string& name) {
    for (const auto& [k, v] : r.headers) {
        if (k == name) {
            return v;
        }
    }
    return {};
}

}  // namespace

TEST(ApiGateway, HealthIsOkWithSecurityHeaders) {
    auto gw = make_gateway();
    const auto r = gw.handle(get("/api/v1/health"));
    EXPECT_EQ(r.status, 200);
    const auto body = nlohmann::json::parse(r.body);
    EXPECT_EQ(body["status"], "ok");
    EXPECT_EQ(body["service"], "podclass");
    EXPECT_EQ(header(r, "X-Request-Id"), "req_test");
    EXPECT_EQ(header(r, "X-Content-Type-Options"), "nosniff");
    EXPECT_EQ(header(r, "Cache-Control"), "no-store");
}

TEST(ApiGateway, NotFoundAndMethodNotAllowedUseTheEnvelope) {
    auto gw = make_gateway();
    const auto nf = gw.handle(get("/api/v1/nothing"));
    EXPECT_EQ(nf.status, 404);
    const auto body = nlohmann::json::parse(nf.body);
    EXPECT_EQ(body["error"]["code"], "not_found");
    EXPECT_EQ(body["error"]["request_id"], "req_test");
    EXPECT_FALSE(body["error"]["retryable"].get<bool>());

    const auto na = gw.handle(post("/api/v1/health", "", ""));
    EXPECT_EQ(na.status, 405);
    EXPECT_EQ(header(na, "Allow"), "GET");
}

TEST(ApiGateway, WrongContentTypeIs415ButEmptyBodyNeedsNone) {
    auto gw = make_gateway();
    EXPECT_EQ(gw.handle(post("/api/v1/echo", "hello", "text/plain")).status, 415);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", "hello", "")).status, 415);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", "{}", "application/json")).status, 200);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", "{}", "Application/JSON; charset=utf-8")).status, 200);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", "", "")).status, 200);  // e.g. a cancel call
}

TEST(ApiGateway, OversizedBodyIs413) {
    GatewayOptions options;
    options.max_body_bytes = 10;
    auto gw = make_gateway(options);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", std::string(11, 'x'), "application/json")).status,
              413);
    EXPECT_EQ(gw.handle(post("/api/v1/echo", std::string(10, 'x'), "application/json")).status,
              200);
}

TEST(ApiGateway, RateLimitGives429WithRetryAfterPerClient) {
    GatewayOptions options;
    options.rate_burst = 2;
    options.rate_per_second = 0.5;
    auto gw = make_gateway(options);
    EXPECT_EQ(gw.handle(get("/api/v1/health", "9.9.9.9")).status, 200);
    EXPECT_EQ(gw.handle(get("/api/v1/health", "9.9.9.9")).status, 200);
    const auto limited = gw.handle(get("/api/v1/health", "9.9.9.9"));
    EXPECT_EQ(limited.status, 429);
    EXPECT_EQ(header(limited, "Retry-After"), "2");
    const auto body = nlohmann::json::parse(limited.body);
    EXPECT_EQ(body["error"]["code"], "rate_limited");
    EXPECT_TRUE(body["error"]["retryable"].get<bool>());
    EXPECT_EQ(gw.handle(get("/api/v1/health", "8.8.8.8")).status, 200);  // other client unaffected
}

TEST(ApiGateway, HandlerExceptionBecomes500WithoutLeakingTheMessage) {
    auto gw = make_gateway();
    const auto r = gw.handle(get("/api/v1/boom"));
    EXPECT_EQ(r.status, 500);
    EXPECT_EQ(r.body.find("secret"), std::string::npos);
    EXPECT_EQ(r.body.find("keys"), std::string::npos);
}

TEST(ApiError, DomainErrorsMapToStatusAndRetryable) {
    EXPECT_EQ(http_status_for(ErrorCode::InvalidArgument), 400);
    EXPECT_EQ(http_status_for(ErrorCode::NotFound), 404);
    EXPECT_EQ(http_status_for(ErrorCode::Conflict), 409);
    EXPECT_EQ(http_status_for(ErrorCode::RateLimited), 429);
    EXPECT_EQ(http_status_for(ErrorCode::ProviderUnavailable), 502);
    EXPECT_EQ(http_status_for(ErrorCode::Timeout), 504);
    EXPECT_EQ(http_status_for(ErrorCode::ContentBlocked), 422);
    EXPECT_EQ(http_status_for(ErrorCode::Internal), 500);
    EXPECT_TRUE(is_retryable(ErrorCode::Timeout));
    EXPECT_FALSE(is_retryable(ErrorCode::InvalidArgument));

    auto gw = make_gateway();
    const auto r = gw.handle(get("/api/v1/fail/limit"));
    EXPECT_EQ(r.status, 429);
    EXPECT_EQ(nlohmann::json::parse(r.body)["error"]["code"], "rate_limited");
}
