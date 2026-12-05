// https_client.hpp - IHttpClient implemented with cpp-httplib + OpenSSL.
//
// This file pair is the ONLY place in the backend that includes httplib.h
// (ADR 0005): swapping the HTTP library later touches nothing else.
#pragma once

#include <chrono>
#include <optional>
#include <string>

#include "providers/http_client.hpp"

namespace podclass::transport {

struct HttpsClientOptions {
    // Optional HTTP proxy for outgoing calls, "http://host:port" (from HTTPS_PROXY).
    std::optional<std::string> proxy;
    // Optional extra CA bundle (PEM). Empty: use the operating system's store
    // (Windows certificate store / OpenSSL default paths).
    std::string ca_cert_file;
    std::chrono::seconds connect_timeout{10};
};

class HttpsClient final : public providers::IHttpClient {
public:
    explicit HttpsClient(HttpsClientOptions options = {});

    // Thread-safe: every call uses its own connection. Cancelling `token`
    // shuts the socket down, so a blocked read returns at once.
    Result<providers::HttpResponse> send(const providers::HttpRequest& request,
                                         std::stop_token token) override;

private:
    HttpsClientOptions options_;
};

}  // namespace podclass::transport
