// router.hpp - maps (method, path) to a handler. Patterns like
// "/api/v1/lessons/{id}/events"; "{name}" matches exactly one non-empty segment.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "api/api_types.hpp"

namespace podclass::api {

struct Route {
    Method method{Method::Get};
    std::string pattern;
    Handler handler;
    // Media types accepted for a non-empty request body (without parameters).
    std::vector<std::string> content_types{"application/json"};
};

struct Lookup {
    enum class Kind { Found, NotFound, MethodNotAllowed };
    Kind kind{Kind::NotFound};
    const Route* route = nullptr;               // Found
    std::map<std::string, std::string> params;  // Found
    std::vector<Method> allowed;                // MethodNotAllowed
};

class Router {
public:
    // Registration happens before the server starts; lookups are then read-only
    // and safe from many threads.
    void add(Route route);
    [[nodiscard]] Lookup find(Method method, std::string_view path) const;

private:
    std::vector<Route> routes_;
};

}  // namespace podclass::api
