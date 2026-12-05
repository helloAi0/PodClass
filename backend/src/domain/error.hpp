// error.hpp - the error type carried by Result<T>.
//
// Every operation that can fail for an *expected* reason (bad input, a provider
// is down, the user cancelled) returns Result<T> holding one of these instead of
// throwing. Exceptions are reserved for programming bugs.
#pragma once

#include <string>
#include <string_view>

namespace podclass {

enum class ErrorCode {
    InvalidArgument,      // caller sent bad data (maps to HTTP 400)
    NotFound,             // lesson / session / segment does not exist (404)
    Conflict,             // e.g. a second generation job for the same session (409)
    RateLimited,          // our limit or the provider's (429)
    ProviderUnavailable,  // LLM / TTS / STT / OCR provider failed or unreachable (502/503)
    Timeout,              // provider took too long (504)
    Cancelled,            // job cancelled by an interrupt; not a real failure
    ParseError,           // provider returned JSON that fails the schema
    ContentBlocked,       // provider's safety filter refused the prompt or answer (422)
    Internal,             // anything else (500)
};

// Stable, lowercase name used in logs and API error bodies, e.g. "not_found".
[[nodiscard]] std::string_view to_string(ErrorCode code) noexcept;

struct Error {
    ErrorCode code{ErrorCode::Internal};
    std::string message;  // safe to show to the user; never contains secrets

    friend bool operator==(const Error&, const Error&) = default;
};

}  // namespace podclass
