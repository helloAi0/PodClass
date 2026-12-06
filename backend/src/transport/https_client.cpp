#include "transport/https_client.hpp"

// cpp-httplib needs this before the include to enable HTTPS; the vcpkg target
// also defines it when built with the "openssl" feature.
#ifndef CPPHTTPLIB_OPENSSL_SUPPORT
#define CPPHTTPLIB_OPENSSL_SUPPORT
#endif
#include <httplib.h>

#include <chrono>
#include <stop_token>
#include <utility>

#include "transport/url.hpp"

namespace podclass::transport {
namespace {

using providers::HttpRequest;
using providers::HttpResponse;

Error map_transport_error(httplib::Error error, const std::string& host, bool read_timed_out) {
    const std::string detail = httplib::to_string(error) + " (" + host + ")";
    // cpp-httplib 0.69 reports an expired read timeout as Error::Read ("Failed
    // to read connection"), the same as a dropped connection. We tell them apart
    // by how long the call took (found by tests/integration ReadTimeoutIsTimeout).
    if (error == httplib::Error::Read && read_timed_out) {
        return {ErrorCode::Timeout, "no response before the read timeout (" + host + ")"};
    }
    switch (error) {
        case httplib::Error::Canceled:
            return {ErrorCode::Cancelled, "request cancelled: " + detail};
        case httplib::Error::ConnectionTimeout:
        case httplib::Error::Timeout:
            return {ErrorCode::Timeout, detail};
        case httplib::Error::SSLServerVerification:
        case httplib::Error::SSLServerHostnameVerification:
        case httplib::Error::SSLLoadingCerts:
            return {ErrorCode::ProviderUnavailable,
                    "TLS certificate check failed: " + detail +
                        ". Check the system clock and any HTTPS-inspecting proxy or antivirus."};
        default:
            return {ErrorCode::ProviderUnavailable, detail};
    }
}

}  // namespace

HttpsClient::HttpsClient(HttpsClientOptions options) : options_(std::move(options)) {}

Result<HttpResponse> HttpsClient::send(const HttpRequest& request, std::stop_token token) {
    auto url = parse_url(request.url);
    if (!url) {
        return std::move(url).error();
    }
    if (token.stop_requested()) {
        return Error{ErrorCode::Cancelled, "request cancelled before sending"};
    }

    httplib::Client client(url->origin());
    if (!client.is_valid()) {
        return Error{ErrorCode::Internal, "could not create HTTP client for " + url->host};
    }
    client.enable_server_certificate_verification(true);  // never disabled
    if (!options_.ca_cert_file.empty()) {
        client.set_ca_cert_path(options_.ca_cert_file);
    }
    // Loopback never goes through a proxy (the usual NO_PROXY rule): a proxy
    // cannot reach this computer's own llama-server, and would see local traffic.
    const bool loopback =
        url->host == "localhost" || url->host == "127.0.0.1" || url->host == "[::1]";
    if (options_.proxy && !loopback) {
        auto proxy = parse_proxy(*options_.proxy);
        if (!proxy) {
            return std::move(proxy).error();
        }
        client.set_proxy(proxy->host, proxy->port);
    }

    using std::chrono::duration_cast;
    client.set_connection_timeout(options_.connect_timeout);
    client.set_read_timeout(duration_cast<std::chrono::seconds>(request.timeout));
    client.set_write_timeout(duration_cast<std::chrono::seconds>(request.timeout));

    httplib::Headers headers;
    std::string content_type = "application/json";
    for (const auto& [name, value] : request.headers) {
        if (name == "Content-Type") {
            content_type = value;
        } else {
            headers.emplace(name, value);
        }
    }

    // Interrupt support: when the token is stopped (from any thread), shut the
    // socket down so the blocked read below returns immediately.
    const std::stop_callback on_stop(token, [&client] { client.stop(); });

    httplib::Result result;
    const auto started = std::chrono::steady_clock::now();
    if (request.method == "POST") {
        result = client.Post(url->path, headers, request.body, content_type);
    } else if (request.method == "GET") {
        result = client.Get(url->path, headers);
    } else {
        return Error{ErrorCode::InvalidArgument, "unsupported HTTP method " + request.method};
    }

    if (token.stop_requested()) {
        return Error{ErrorCode::Cancelled, "request cancelled"};
    }
    if (!result) {
        const bool read_timed_out = std::chrono::steady_clock::now() - started >=
                                    request.timeout - std::chrono::milliseconds(50);
        return map_transport_error(result.error(), url->host, read_timed_out);
    }
    return HttpResponse{result->status, std::move(result->body)};
}

}  // namespace podclass::transport
