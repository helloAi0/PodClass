// podclass-server - the PodClass HTTP backend.
//
//   podclass_server [--host 127.0.0.1] [--port 8080] [--env-file .env]
//
// Phase 3 Task 1: health endpoint + the gateway (limits, error envelope).
// Lesson endpoints arrive in Tasks 2-5. Ctrl+C stops the server cleanly.
#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>

#include "api/api_gateway.hpp"
#include "api/core_routes.hpp"
#include "config/build_info.hpp"
#include "transport/http_server.hpp"

namespace {

volatile std::sig_atomic_t g_stop = 0;

extern "C" void on_signal(int /*signal*/) {
    g_stop = 1;
}

}  // namespace

int main(int argc, char** argv) {
    podclass::transport::HttpServerOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            options.host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            try {
                options.port = std::stoi(argv[++i]);
            } catch (const std::exception&) {
                options.port = -1;
            }
            if (options.port < 0 || options.port > 65535) {
                std::cerr << "error: --port must be 0..65535\n";
                return 1;
            }
        } else {
            std::cerr << "Usage: podclass_server [--host 127.0.0.1] [--port 8080]\n";
            return 1;
        }
    }

    podclass::api::Router router;
    podclass::api::register_core_routes(router);
    auto gateway = std::make_shared<podclass::api::ApiGateway>(std::move(router),
                                                               podclass::api::GatewayOptions{});
    podclass::transport::HttpServer server(gateway, options);
    const auto port = server.start();
    if (!port) {
        std::cerr << "error: " << port.error().message << '\n';
        return 2;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::cout << podclass::build_summary() << '\n'
              << "Listening on http://" << options.host << ':' << *port << "/api/v1/health\n";
    if (options.host != "127.0.0.1" && options.host != "localhost") {
        std::cout << "warning: listening beyond this computer; there is no login yet (ADR 0006).\n";
    }
    std::cout << "Press Ctrl+C to stop.\n";
    while (g_stop == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::cout << "Stopping...\n";
    server.stop();
    return 0;
}
