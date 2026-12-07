#include "transport/http_server.hpp"

#include <httplib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <random>
#include <thread>

namespace podclass::transport {
namespace {

std::string new_request_id() {
    // Random, unguessable, never taken from the client (log-injection safe).
    thread_local std::mt19937_64 engine{std::random_device{}()};
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "req_%08x",
                  static_cast<unsigned>(engine() & 0xFFFFFFFFU));
    return buffer;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool to_method(const std::string& name, api::Method& out) {
    if (name == "GET" || name == "HEAD") {
        out = api::Method::Get;
    } else if (name == "POST") {
        out = api::Method::Post;
    } else if (name == "PUT") {
        out = api::Method::Put;
    } else if (name == "PATCH") {
        out = api::Method::Patch;
    } else if (name == "DELETE") {
        out = api::Method::Delete;
    } else {
        return false;
    }
    return true;
}

class HttplibSink final : public api::StreamSink {
public:
    explicit HttplibSink(httplib::DataSink& sink) : sink_(sink) {}
    bool write(std::string_view chunk) override {
        return sink_.is_writable() && sink_.write(chunk.data(), chunk.size());
    }

private:
    httplib::DataSink& sink_;
};

void write(const api::ApiResponse& in, httplib::Response& out) {
    out.status = in.status;
    for (const auto& [name, value] : in.headers) {
        out.set_header(name, value);
    }
    if (in.stream) {
        // One provider call runs the whole stream, then closes it.
        auto body = in.stream;
        out.set_chunked_content_provider(in.content_type,
                                         [body](std::size_t /*offset*/, httplib::DataSink& sink) {
                                             HttplibSink adapter(sink);
                                             body(adapter);
                                             sink.done();
                                             return true;
                                         });
        return;
    }
    out.set_content(in.body, in.content_type);
}

}  // namespace

struct HttpServer::Impl {
    std::shared_ptr<api::ApiGateway> gateway;
    HttpServerOptions options;
    httplib::Server server;
    std::jthread thread;
    std::stop_source stop;  // requested first in stop(): open streams must end
    std::mutex mutex;
    bool started = false;
};

HttpServer::HttpServer(std::shared_ptr<api::ApiGateway> gateway, HttpServerOptions options)
    : impl_(std::make_unique<Impl>()) {
    impl_->gateway = std::move(gateway);
    impl_->options = std::move(options);
}

HttpServer::~HttpServer() {
    stop();
}

Result<int> HttpServer::start() {
    const std::lock_guard lock(impl_->mutex);
    if (impl_->started) {
        return Error{ErrorCode::Conflict, "the server is already running"};
    }
    auto& server = impl_->server;
    const auto& options = impl_->options;
    const auto gateway = impl_->gateway;

    const auto threads = static_cast<std::size_t>(std::max(1, options.worker_threads));
    server.new_task_queue = [threads] { return new httplib::ThreadPool(threads); };
    // httplib's default sets SO_REUSEPORT on Linux, which lets a second server
    // share our port silently, and SO_REUSEADDR on Windows, which lets another
    // program steal it. Refuse both: one owner per port.
    server.set_socket_options([](socket_t sock) {
#ifdef _WIN32
        httplib::set_socket_opt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
        httplib::set_socket_opt(sock, SOL_SOCKET, SO_REUSEADDR, 1);  // quick restarts only
#endif
    });
    server.set_read_timeout(options.read_timeout_seconds);
    server.set_write_timeout(options.write_timeout_seconds);
    // Over-size bodies are refused by the library itself (413) before they are
    // buffered; the error handler below wraps that in our JSON envelope.
    server.set_payload_max_length(gateway->options().max_body_bytes);

    impl_->stop = std::stop_source{};
    const auto server_stop = impl_->stop.get_token();
    const auto dispatch = [gateway, server_stop](const httplib::Request& req,
                                                 httplib::Response& res) {
        api::ApiRequest request;
        if (!to_method(req.method, request.method)) {
            write(api::error_response(405, "method_not_allowed", "unsupported method", false,
                                      new_request_id()),
                  res);
            return;
        }
        request.path = req.path;
        request.body = req.body;
        request.client_ip = req.remote_addr;
        request.request_id = new_request_id();
        request.server_stop = server_stop;
        for (const auto& [name, value] : req.headers) {
            request.headers[lower(name)] = value;
        }
        for (const auto& [name, value] : req.params) {
            request.query[name] = value;
        }
        auto response = gateway->handle(std::move(request));
        if (response.status == 206) {
            // The handler already sliced the body and set Content-Range. httplib
            // would slice it AGAIN from the request's Range header (a 100-byte
            // body asked for "bytes=44-143" came back as 44-99/100). Forget the
            // parsed ranges so the response goes out exactly as built. The
            // request object is httplib's own non-const one; it passes it as const.
            const_cast<httplib::Request&>(req).ranges.clear();
        }
        write(response, res);
    };
    server.Get(".*", dispatch);
    server.Post(".*", dispatch);
    server.Put(".*", dispatch);
    server.Patch(".*", dispatch);
    server.Delete(".*", dispatch);

    // Statuses produced by the library itself (413, 408, 400 ...) arrive with an
    // empty body: give them the same envelope as every other error.
    server.set_error_handler([](const httplib::Request&, httplib::Response& res) {
        if (res.body.empty()) {
            const auto code = api::code_for_status(res.status);
            write(api::error_response(res.status, code, "the request was rejected", false,
                                      new_request_id()),
                  res);
        }
    });
    server.set_exception_handler(
        [](const httplib::Request&, httplib::Response& res, std::exception_ptr) {
            write(api::error_response(500, "internal", "unexpected server error", false,
                                      new_request_id()),
                  res);
        });

    int port = options.port;
    if (port == 0) {
        port = server.bind_to_any_port(options.host);
        if (port < 0) {
            return Error{ErrorCode::Internal, "cannot bind to " + options.host};
        }
    } else if (!server.bind_to_port(options.host, port)) {
        return Error{ErrorCode::Internal, "cannot listen on " + options.host + ":" +
                                              std::to_string(port) +
                                              " (is another program using that port?)"};
    }
    impl_->thread = std::jthread([this] { impl_->server.listen_after_bind(); });
    server.wait_until_ready();
    impl_->started = true;
    return port;
}

void HttpServer::stop() {
    const std::lock_guard lock(impl_->mutex);
    if (!impl_->started) {
        return;
    }
    impl_->stop.request_stop();  // streaming handlers return, freeing their workers
    impl_->server.stop();
    if (impl_->thread.joinable()) {
        impl_->thread.join();
    }
    impl_->started = false;
}

}  // namespace podclass::transport
