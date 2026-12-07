// http_server.hpp - the HTTP listener. Adapts cpp-httplib to ApiGateway; this
// pair of files (with https_client.cpp) is the only place that includes
// httplib.h (ADR 0005).
#pragma once

#include <memory>
#include <string>

#include "api/api_gateway.hpp"
#include "domain/result.hpp"

namespace podclass::transport {

struct HttpServerOptions {
    // Loopback by default: a developer machine must not expose the API to the
    // network unless asked ("--host 0.0.0.0").
    std::string host = "127.0.0.1";
    int port = 8080;          // 0 = let the OS pick a free port (tests)
    int worker_threads = 16;  // each open SSE stream holds one (ADR 0005); streams are capped at 8
    int read_timeout_seconds = 10;
    int write_timeout_seconds = 10;
};

class HttpServer {
public:
    HttpServer(std::shared_ptr<api::ApiGateway> gateway, HttpServerOptions options);
    ~HttpServer();  // stops the server and joins its thread

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    // Binds, then serves on a background thread. Returns the bound port.
    // Fails (ProviderUnavailable is not used here) with Internal if the port is taken.
    [[nodiscard]] Result<int> start();

    // Stops accepting, lets in-flight handlers finish, joins. Idempotent.
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace podclass::transport
