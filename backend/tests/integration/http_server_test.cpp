// Real sockets: podclass HttpServer on a free port, driven by httplib::Client.
#include "transport/http_server.hpp"

#include <gtest/gtest.h>
#include <httplib.h>

#include <nlohmann/json.hpp>

#include "api/api_gateway.hpp"
#include "api/core_routes.hpp"

using namespace podclass;

namespace {

class RunningServer {
public:
    explicit RunningServer(api::GatewayOptions options = {}) {
        api::Router router;
        api::register_core_routes(router);
        router.add({api::Method::Post, "/api/v1/echo", [](const api::ApiRequest& r) {
                        return api::json_response(
                            200, {{"len", r.body.size()},
                                  {"ip", r.client_ip},
                                  {"id", r.request_id},
                                  {"q", r.query.count("a") ? r.query.at("a") : ""}});
                    }});
        router.add(
            {api::Method::Get, "/api/v1/boom",
             [](const api::ApiRequest&) -> api::ApiResponse { throw std::runtime_error("boom"); }});
        auto gateway = std::make_shared<api::ApiGateway>(std::move(router), options);
        transport::HttpServerOptions http;
        http.port = 0;
        server_ = std::make_unique<transport::HttpServer>(gateway, http);
        const auto port = server_->start();
        EXPECT_TRUE(port.has_value());
        port_ = port.value_or(0);
    }
    [[nodiscard]] httplib::Client client() const {
        httplib::Client c("127.0.0.1", port_);
        c.set_read_timeout(5);
        return c;
    }

private:
    std::unique_ptr<transport::HttpServer> server_;
    int port_ = 0;
};

}  // namespace

TEST(HttpServer, HealthOverARealSocket) {
    RunningServer s;
    auto c = s.client();
    const auto res = c.Get("/api/v1/health");
    ASSERT_TRUE(res);
    EXPECT_EQ(res->status, 200);
    EXPECT_EQ(nlohmann::json::parse(res->body)["status"], "ok");
    EXPECT_TRUE(res->has_header("X-Request-Id"));
    EXPECT_EQ(res->get_header_value("Content-Type").substr(0, 16), "application/json");
}

TEST(HttpServer, UnknownRouteAndWrongMethod) {
    RunningServer s;
    auto c = s.client();
    const auto nf = c.Get("/api/v1/zzz");
    ASSERT_TRUE(nf);
    EXPECT_EQ(nf->status, 404);
    EXPECT_EQ(nlohmann::json::parse(nf->body)["error"]["code"], "not_found");
    const auto na = c.Post("/api/v1/health", "", "application/json");
    ASSERT_TRUE(na);
    EXPECT_EQ(na->status, 405);
    EXPECT_EQ(na->get_header_value("Allow"), "GET");
}

TEST(HttpServer, PostBodyQueryAndRequestId) {
    RunningServer s;
    auto c = s.client();
    const auto res = c.Post("/api/v1/echo?a=1", R"({"x":1})", "application/json");
    ASSERT_TRUE(res);
    ASSERT_EQ(res->status, 200);
    const auto body = nlohmann::json::parse(res->body);
    EXPECT_EQ(body["len"], 7);
    EXPECT_EQ(body["q"], "1");
    EXPECT_EQ(body["ip"], "127.0.0.1");
    EXPECT_EQ(body["id"].get<std::string>().substr(0, 4), "req_");
    EXPECT_EQ(res->get_header_value("X-Request-Id"), body["id"].get<std::string>());
}

TEST(HttpServer, WrongContentTypeIs415) {
    RunningServer s;
    auto c = s.client();
    const auto res = c.Post("/api/v1/echo", "hi", "text/plain");
    ASSERT_TRUE(res);
    EXPECT_EQ(res->status, 415);
    EXPECT_EQ(nlohmann::json::parse(res->body)["error"]["code"], "unsupported_media_type");
}

TEST(HttpServer, OversizedBodyIs413WithTheEnvelope) {
    api::GatewayOptions options;
    options.max_body_bytes = 100;
    RunningServer s(options);
    auto c = s.client();
    const auto res = c.Post("/api/v1/echo", std::string(5000, 'x'), "application/json");
    ASSERT_TRUE(res);
    EXPECT_EQ(res->status, 413);
    EXPECT_EQ(nlohmann::json::parse(res->body)["error"]["code"], "payload_too_large");
}

TEST(HttpServer, RateLimitIs429WithRetryAfter) {
    api::GatewayOptions options;
    options.rate_burst = 3;
    options.rate_per_second = 0.1;
    RunningServer s(options);
    auto c = s.client();
    int ok = 0;
    int limited = 0;
    for (int i = 0; i < 6; ++i) {
        const auto res = c.Get("/api/v1/health");
        ASSERT_TRUE(res);
        if (res->status == 200) {
            ++ok;
        } else {
            ASSERT_EQ(res->status, 429);
            EXPECT_TRUE(res->has_header("Retry-After"));
            EXPECT_EQ(nlohmann::json::parse(res->body)["error"]["code"], "rate_limited");
            ++limited;
        }
    }
    EXPECT_EQ(ok, 3);
    EXPECT_EQ(limited, 3);
}

TEST(HttpServer, HandlerExceptionIs500AndServerKeepsServing) {
    RunningServer s;
    auto c = s.client();
    const auto boom = c.Get("/api/v1/boom");
    ASSERT_TRUE(boom);
    EXPECT_EQ(boom->status, 500);
    EXPECT_EQ(boom->body.find("boom\""), std::string::npos);
    const auto again = c.Get("/api/v1/health");
    ASSERT_TRUE(again);
    EXPECT_EQ(again->status, 200);
}

TEST(HttpServer, SecondStartFailsAndStopIsIdempotent) {
    api::Router router;
    api::register_core_routes(router);
    auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
    transport::HttpServerOptions http;
    http.port = 0;
    transport::HttpServer server(gateway, http);
    ASSERT_TRUE(server.start().has_value());
    EXPECT_EQ(server.start().error().code, ErrorCode::Conflict);
    server.stop();
    server.stop();
}

TEST(HttpServer, PortAlreadyInUseGivesAClearError) {
    api::Router router;
    api::register_core_routes(router);
    auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
    transport::HttpServerOptions http;
    http.port = 0;
    transport::HttpServer first(gateway, http);
    const auto port = first.start();
    ASSERT_TRUE(port.has_value());
    http.port = *port;
    transport::HttpServer second(gateway, http);
    const auto r = second.start();
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("port"), std::string::npos);
}

TEST(HttpServer, ARangeResponseBuiltByAHandlerIsNotSlicedAgain) {
    api::Router router;
    router.add({api::Method::Get, "/api/v1/slice", [](const api::ApiRequest&) {
                    api::ApiResponse r;
                    r.status = 206;
                    r.content_type = "audio/wav";
                    r.body = std::string(100, 'x');  // already the requested slice
                    r.headers.emplace_back("Content-Range", "bytes 44-143/1000");
                    return r;
                }});
    auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
    transport::HttpServerOptions http;
    http.port = 0;
    transport::HttpServer server(gateway, http);
    const auto port = server.start();
    ASSERT_TRUE(port.has_value());
    httplib::Client c("127.0.0.1", *port);
    c.set_read_timeout(5);
    const auto res = c.Get("/api/v1/slice", httplib::Headers{{"Range", "bytes=44-143"}});
    ASSERT_TRUE(res);
    EXPECT_EQ(res->status, 206);
    EXPECT_EQ(res->body.size(), 100U);
    EXPECT_EQ(res->get_header_value("Content-Range"), "bytes 44-143/1000");
    EXPECT_EQ(res->get_header_value_count("Content-Range"), 1U);
    server.stop();
}
