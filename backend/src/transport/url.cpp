#include "transport/url.hpp"

#include <charconv>
#include <utility>

namespace podclass::transport {

std::string UrlParts::origin() const {
    return scheme + "://" + host + ":" + std::to_string(port);
}

namespace {

// Shared by parse_url and parse_proxy: everything except the http-only-for-
// localhost rule.
Result<UrlParts> split_url(std::string_view url) {
    UrlParts out;
    const auto scheme_end = url.find("://");
    if (scheme_end == std::string_view::npos) {
        return Error{ErrorCode::InvalidArgument, "URL has no scheme: " + std::string(url)};
    }
    out.scheme = std::string(url.substr(0, scheme_end));
    if (out.scheme != "https" && out.scheme != "http") {
        return Error{ErrorCode::InvalidArgument, "unsupported URL scheme: " + out.scheme};
    }
    std::string_view rest = url.substr(scheme_end + 3);

    const auto path_start = rest.find('/');
    std::string_view authority = rest.substr(0, path_start);
    out.path = path_start == std::string_view::npos ? "/" : std::string(rest.substr(path_start));

    // Port: "host:8080", or "[::1]:8080" for IPv6 literals.
    std::string_view port_text;
    if (!authority.empty() && authority.front() == '[') {
        const auto close = authority.find(']');
        if (close == std::string_view::npos) {
            return Error{ErrorCode::InvalidArgument, "bad IPv6 host in URL"};
        }
        out.host = std::string(authority.substr(0, close + 1));
        if (close + 1 < authority.size() && authority[close + 1] == ':') {
            port_text = authority.substr(close + 2);
        }
    } else {
        const auto colon = authority.rfind(':');
        out.host = std::string(authority.substr(0, colon));
        if (colon != std::string_view::npos) {
            port_text = authority.substr(colon + 1);
        }
    }
    if (out.host.empty() || out.host.find('@') != std::string::npos) {
        // '@' would mean credentials in the URL: never allowed.
        return Error{ErrorCode::InvalidArgument, "URL has no valid host"};
    }

    out.port = out.scheme == "https" ? 443 : 80;
    if (!port_text.empty()) {
        int port = 0;
        const auto [ptr, ec] =
            std::from_chars(port_text.data(), port_text.data() + port_text.size(), port);
        if (ec != std::errc{} || ptr != port_text.data() + port_text.size() || port <= 0 ||
            port > 65535) {
            return Error{ErrorCode::InvalidArgument, "bad port in URL"};
        }
        out.port = port;
    }
    return out;
}

}  // namespace

Result<UrlParts> parse_url(std::string_view url) {
    auto parsed = split_url(url);
    if (!parsed) {
        return parsed;
    }
    UrlParts out = std::move(parsed).value();
    if (out.scheme == "http") {
        const bool local =
            out.host == "localhost" || out.host == "127.0.0.1" || out.host == "[::1]";
        if (!local) {
            return Error{ErrorCode::InvalidArgument,
                         "plain http:// is only allowed for localhost; use https://"};
        }
    }
    return out;
}

}  // namespace podclass::transport

namespace podclass::transport {

Result<ProxyAddress> parse_proxy(std::string_view proxy) {
    auto parsed = split_url(proxy);
    if (!parsed || parsed->scheme != "http") {
        return Error{ErrorCode::InvalidArgument, "HTTPS_PROXY must look like http://host:port"};
    }
    return ProxyAddress{parsed->host, parsed->port};
}

}  // namespace podclass::transport
