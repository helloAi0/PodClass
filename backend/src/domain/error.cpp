#include "domain/error.hpp"

namespace podclass {

std::string_view to_string(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::InvalidArgument:
            return "invalid_argument";
        case ErrorCode::NotFound:
            return "not_found";
        case ErrorCode::Conflict:
            return "conflict";
        case ErrorCode::RateLimited:
            return "rate_limited";
        case ErrorCode::ProviderUnavailable:
            return "provider_unavailable";
        case ErrorCode::Timeout:
            return "timeout";
        case ErrorCode::Cancelled:
            return "cancelled";
        case ErrorCode::ParseError:
            return "parse_error";
        case ErrorCode::ContentBlocked:
            return "content_blocked";
        case ErrorCode::Internal:
            return "internal";
    }
    return "internal";  // unreachable for valid enum values
}

}  // namespace podclass
