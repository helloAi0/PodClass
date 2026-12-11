#include "providers/gemini/gemini_provider.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "util/base64.hpp"

namespace podclass::providers::gemini {
namespace {

using nlohmann::json;

// Provider error messages are shown in logs and may reach the UI; keep them short.
constexpr std::size_t kMaxProviderMessage = 300;

std::string truncate(std::string_view s) {
    if (s.size() <= kMaxProviderMessage) {
        return std::string(s);
    }
    return std::string(s.substr(0, kMaxProviderMessage)) + "...";
}

// Gemini errors look like {"error":{"code":429,"message":"...","status":"RESOURCE_EXHAUSTED"}}.
std::string provider_error_message(const json& body) {
    if (body.is_object() && body.contains("error") && body["error"].is_object()) {
        const auto& err = body["error"];
        std::string status = err.value("status", "");
        std::string message = err.value("message", "");
        return truncate(status.empty() ? message : status + ": " + message);
    }
    return {};
}

Error http_status_error(int status, const std::string& detail) {
    const std::string suffix = detail.empty() ? "" : " (" + detail + ")";
    const std::string prefix = "Gemini HTTP " + std::to_string(status);
    switch (status) {
        case 400:
            return {ErrorCode::InvalidArgument, prefix + ": request rejected" + suffix};
        case 401:
        case 403:
            return {ErrorCode::ProviderUnavailable,
                    prefix + ": API key missing, invalid or not permitted; check GEMINI_API_KEY" +
                        suffix};
        case 404:
            return {ErrorCode::ProviderUnavailable,
                    prefix + ": model not found; check PODCLASS_GEMINI_MODEL" + suffix};
        case 429:
            return {ErrorCode::RateLimited, prefix + ": free-tier rate limit reached" + suffix};
        case 504:
            return {ErrorCode::Timeout, prefix + ": provider timed out" + suffix};
        default:
            return {ErrorCode::ProviderUnavailable, prefix + suffix};
    }
}

int int_or_zero(const json& obj, const char* key) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_number_integer()) {
        return obj[key].get<int>();
    }
    return 0;
}

}  // namespace

json build_request_body(const LlmRequest& request) {
    // Pictures first, then the text, as Google's vision examples do.
    json parts = json::array();
    for (const auto& image : request.images) {
        parts.push_back({{"inlineData", {{"mimeType", image.mime_type}, {"data", util::base64_encode(image.bytes)}}}});
    }
    parts.push_back({{"text", request.user_content}});
    json body = {
        // Trusted instructions travel separately from untrusted content: one
        // layer of the prompt-injection defence (SECURITY_AND_PRIVACY.md §5).
        {"systemInstruction", {{"parts", json::array({{{"text", request.system_instruction}}})}}},
        {"contents", json::array({{{"role", "user"},
                                   {"parts", std::move(parts)}}})},
        {"generationConfig",
         {{"temperature", request.temperature}, {"maxOutputTokens", request.max_output_tokens}}},
    };
    if (request.response_schema) {
        // Structured output. These are the field names the official SDKs send
        // (response_mime_type / response_json_schema). Google's REST page also
        // shows a newer generationConfig.responseFormat.text form; the first
        // live call (Phase 2, Task 2) confirms which this API version accepts.
        body["generationConfig"]["responseMimeType"] = "application/json";
        body["generationConfig"]["responseJsonSchema"] = *request.response_schema;
    }
    return body;
}

Result<LlmResponse> parse_response(int http_status, std::string_view body_text,
                                   std::string_view requested_model) {
    const json body = json::parse(body_text, nullptr, /*allow_exceptions=*/false);

    if (http_status < 200 || http_status >= 300) {
        return http_status_error(
            http_status, body.is_discarded() ? std::string{} : provider_error_message(body));
    }
    if (body.is_discarded() || !body.is_object()) {
        return Error{ErrorCode::ProviderUnavailable, "Gemini returned a body that is not JSON"};
    }

    // The prompt itself was refused by the safety filters: no candidates at all.
    if (body.contains("promptFeedback") && body["promptFeedback"].contains("blockReason")) {
        return Error{ErrorCode::ContentBlocked,
                     "Gemini blocked the prompt: " +
                         body["promptFeedback"]["blockReason"].get<std::string>()};
    }

    if (!body.contains("candidates") || !body["candidates"].is_array() ||
        body["candidates"].empty()) {
        return Error{ErrorCode::ParseError, "Gemini returned no candidates"};
    }
    const json& candidate = body["candidates"][0];
    const std::string finish = candidate.value("finishReason", "");

    if (finish == "SAFETY" || finish == "PROHIBITED_CONTENT" || finish == "BLOCKLIST" ||
        finish == "SPII" || finish == "RECITATION") {
        return Error{ErrorCode::ContentBlocked, "Gemini stopped the answer: " + finish};
    }
    if (finish == "MAX_TOKENS") {
        // A cut-off JSON lesson is unusable; the caller may retry with fewer segments.
        return Error{ErrorCode::ParseError, "Gemini answer was cut off at the token limit"};
    }

    // The answer may be split over several parts; join the text parts.
    std::string text;
    if (candidate.contains("content") && candidate["content"].contains("parts") &&
        candidate["content"]["parts"].is_array()) {
        for (const auto& part : candidate["content"]["parts"]) {
            // Skip "thought" parts some models return alongside the answer.
            if (part.contains("text") && part["text"].is_string() &&
                !part.value("thought", false)) {
                text += part["text"].get<std::string>();
            }
        }
    }
    if (text.empty()) {
        return Error{ErrorCode::ParseError, "Gemini returned an empty answer (finishReason: " +
                                                (finish.empty() ? std::string("none") : finish) +
                                                ")"};
    }

    LlmResponse out;
    out.text = std::move(text);
    out.model = body.value("modelVersion", std::string(requested_model));
    out.finish_reason = finish;
    if (body.contains("usageMetadata")) {
        out.input_tokens = int_or_zero(body["usageMetadata"], "promptTokenCount");
        out.output_tokens = int_or_zero(body["usageMetadata"], "candidatesTokenCount");
    }
    return out;
}

GeminiProvider::GeminiProvider(GeminiConfig config, std::shared_ptr<IHttpClient> http)
    : config_(std::move(config)), http_(std::move(http)) {}

Result<LlmResponse> GeminiProvider::complete(const LlmRequest& request, std::stop_token token) {
    if (token.stop_requested()) {
        return Error{ErrorCode::Cancelled, "cancelled before calling Gemini"};
    }
    if (config_.api_key.empty()) {
        return Error{ErrorCode::ProviderUnavailable, "GEMINI_API_KEY is not set"};
    }

    HttpRequest http_request;
    http_request.method = "POST";
    // The key goes in a header, not in the URL (?key=...), so it can't leak
    // through URL logging.
    http_request.url = config_.base_url + "/models/" + config_.model + ":generateContent";
    http_request.headers = {{"Content-Type", "application/json"},
                            {"x-goog-api-key", config_.api_key}};
    http_request.body = build_request_body(request).dump();

    auto response = http_->send(http_request, token);
    if (!response) {
        return std::move(response).error();
    }
    if (token.stop_requested()) {
        return Error{ErrorCode::Cancelled, "cancelled while Gemini was answering"};
    }
    return parse_response(response->status, response->body, config_.model);
}

}  // namespace podclass::providers::gemini
