#include "api/router.hpp"

#include <algorithm>

namespace podclass::api {
namespace {

std::vector<std::string_view> split(std::string_view path) {
    std::vector<std::string_view> parts;
    for (;;) {
        const auto slash = path.find('/');
        parts.push_back(path.substr(0, slash));
        if (slash == std::string_view::npos) {
            return parts;  // "a/" yields {"a", ""}: a trailing slash is a different path
        }
        path.remove_prefix(slash + 1);
    }
}

// Returns true and fills `params` when `path` fits `pattern`.
bool matches(std::string_view pattern, std::string_view path,
             std::map<std::string, std::string>& params) {
    const auto pat = split(pattern);
    const auto got = split(path);
    if (pat.size() != got.size()) {
        return false;
    }
    std::map<std::string, std::string> found;
    for (std::size_t i = 0; i < pat.size(); ++i) {
        if (pat[i].size() >= 2 && pat[i].front() == '{' && pat[i].back() == '}') {
            if (got[i].empty()) {
                return false;
            }
            found.emplace(std::string(pat[i].substr(1, pat[i].size() - 2)), std::string(got[i]));
        } else if (pat[i] != got[i]) {
            return false;
        }
    }
    params = std::move(found);
    return true;
}

}  // namespace

void Router::add(Route route) {
    routes_.push_back(std::move(route));
}

std::size_t Router::largest_body_limit() const noexcept {
    std::size_t largest = 0;
    for (const auto& route : routes_) largest = std::max(largest, route.max_body_bytes);
    return largest;
}

Lookup Router::find(Method method, std::string_view path) const {
    Lookup result;
    for (const auto& route : routes_) {
        std::map<std::string, std::string> params;
        if (!matches(route.pattern, path, params)) {
            continue;
        }
        if (route.method == method) {
            result.kind = Lookup::Kind::Found;
            result.route = &route;
            result.params = std::move(params);
            return result;
        }
        if (std::find(result.allowed.begin(), result.allowed.end(), route.method) ==
            result.allowed.end()) {
            result.allowed.push_back(route.method);
        }
    }
    result.kind = result.allowed.empty() ? Lookup::Kind::NotFound : Lookup::Kind::MethodNotAllowed;
    return result;
}

}  // namespace podclass::api
