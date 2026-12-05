// http_client.hpp - the one interface providers use to make HTTP calls.
//
// Providers never include an HTTP library directly. They talk to IHttpClient,
// so tests can substitute a fake (no network, no API key) and the real
// implementation (cpp-httplib + OpenSSL, Phase 2 Task 2) stays in one place.
#pragma once

#include <chrono>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

#include "domain/result.hpp"

namespace podclass::providers {

struct HttpRequest {
    std::string method = "POST";
    std::string url;  // full https URL; must never contain secrets (they get logged)
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::chrono::milliseconds timeout{60'000};
};

struct HttpResponse {
    int status = 0;
    std::string body;
};

class IHttpClient {
public:
    virtual ~IHttpClient() = default;

    // Returns the response for *any* HTTP status (4xx/5xx included): mapping
    // statuses to errors is the provider's job. Returns an Error only when no
    // response arrived: ProviderUnavailable (DNS, TLS, connection), Timeout,
    // or Cancelled (token stopped).
    virtual Result<HttpResponse> send(const HttpRequest& request, std::stop_token token) = 0;

protected:
    IHttpClient() = default;
    IHttpClient(const IHttpClient&) = default;
    IHttpClient& operator=(const IHttpClient&) = default;
};

}  // namespace podclass::providers
