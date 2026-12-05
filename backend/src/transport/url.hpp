// url.hpp - minimal URL splitting for outgoing provider calls.
#pragma once

#include <string>
#include <string_view>

#include "domain/result.hpp"

namespace podclass::transport {

struct UrlParts {
    std::string scheme;  // "https" or "http"
    std::string host;    // "generativelanguage.googleapis.com"
    int port = 0;        // 443 / 80 unless given explicitly
    std::string path;    // "/v1beta/models/x:generateContent" (always starts with '/')

    // "https://host:port", the form cpp-httplib's Client expects.
    [[nodiscard]] std::string origin() const;
};

// Accepts https:// for any host, and plain http:// only for local servers
// (localhost, 127.0.0.1, [::1]) such as llama-server in Private mode.
// Everything else is rejected, so an API key can never be sent unencrypted.
[[nodiscard]] Result<UrlParts> parse_url(std::string_view url);

struct ProxyAddress {
    std::string host;
    int port = 0;
};

// Parses an HTTP proxy setting such as "http://proxy.example:3128" (the format of
// the HTTPS_PROXY environment variable). Only http:// proxies are supported:
// TLS to the provider still runs end to end through the proxy's CONNECT tunnel.
[[nodiscard]] Result<ProxyAddress> parse_proxy(std::string_view proxy);

}  // namespace podclass::transport
