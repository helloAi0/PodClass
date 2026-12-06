#include "api/api_types.hpp"

namespace podclass::api {

const char* to_string(Method method) noexcept {
    switch (method) {
        case Method::Get:
            return "GET";
        case Method::Post:
            return "POST";
        case Method::Put:
            return "PUT";
        case Method::Patch:
            return "PATCH";
        case Method::Delete:
            return "DELETE";
    }
    return "GET";
}

ApiResponse json_response(int status, const nlohmann::json& body) {
    ApiResponse r;
    r.status = status;
    // error_handler_t::replace: invalid UTF-8 from a provider can never make dump() throw.
    r.body = body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    return r;
}

ApiResponse error_response(int status, std::string_view code, std::string_view message,
                           bool retryable, std::string_view request_id) {
    return json_response(status, {{"error",
                                   {{"code", std::string(code)},
                                    {"message", std::string(message)},
                                    {"retryable", retryable},
                                    {"request_id", std::string(request_id)}}}});
}

ApiResponse error_response(const Error& error, std::string_view request_id) {
    return error_response(http_status_for(error.code), to_string(error.code), error.message,
                          is_retryable(error.code), request_id);
}

int http_status_for(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::InvalidArgument:
            return 400;
        case ErrorCode::NotFound:
            return 404;
        case ErrorCode::Conflict:
            return 409;
        case ErrorCode::RateLimited:
            return 429;
        case ErrorCode::ProviderUnavailable:
            return 502;
        case ErrorCode::Timeout:
            return 504;
        case ErrorCode::Cancelled:
            return 409;
        case ErrorCode::ParseError:
            return 502;  // the upstream model answered badly
        case ErrorCode::ContentBlocked:
            return 422;
        case ErrorCode::Internal:
            return 500;
    }
    return 500;
}

bool is_retryable(ErrorCode code) noexcept {
    return code == ErrorCode::RateLimited || code == ErrorCode::ProviderUnavailable ||
           code == ErrorCode::Timeout;
}

std::string_view code_for_status(int status) noexcept {
    switch (status) {
        case 400:
            return "invalid_argument";
        case 404:
            return "not_found";
        case 405:
            return "method_not_allowed";
        case 408:
            return "request_timeout";
        case 413:
            return "payload_too_large";
        case 414:
            return "uri_too_long";
        case 415:
            return "unsupported_media_type";
        case 429:
            return "rate_limited";
        case 431:
            return "header_too_large";
        default:
            return status >= 500 ? "internal" : "invalid_argument";
    }
}

}  // namespace podclass::api
