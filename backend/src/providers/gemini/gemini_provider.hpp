// gemini_provider.hpp - ILLMProvider for the Google Gemini API (free tier
// default, ADR 0001). REST: POST {base_url}/models/{model}:generateContent with
// the key in the x-goog-api-key header.
#pragma once

#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

#include "providers/http_client.hpp"
#include "providers/llm_provider.hpp"

namespace podclass::providers::gemini {

struct GeminiConfig {
    std::string api_key;  // from the GEMINI_API_KEY environment variable; never logged
    // Free-tier model per Google's pricing page (checked 2026-12-05). Model IDs
    // change often, so this is configurable (PODCLASS_GEMINI_MODEL).
    std::string model = "gemini-3.5-flash";
    std::string base_url = "https://generativelanguage.googleapis.com/v1beta";
};

// --- Pure functions: no network, unit-tested directly ------------------------

// The JSON body sent to generateContent.
[[nodiscard]] nlohmann::json build_request_body(const LlmRequest& request);

// Turns any HTTP status + body from generateContent into a Result.
[[nodiscard]] Result<LlmResponse> parse_response(int http_status, std::string_view body,
                                                 std::string_view requested_model);

// --- The provider ----------------------------------------------------------------

class GeminiProvider final : public ILLMProvider {
public:
    GeminiProvider(GeminiConfig config, std::shared_ptr<IHttpClient> http);

    [[nodiscard]] std::string_view name() const noexcept override { return "gemini"; }
    [[nodiscard]] bool supports_images() const noexcept override { return true; }
    Result<LlmResponse> complete(const LlmRequest& request, std::stop_token token) override;

private:
    GeminiConfig config_;
    std::shared_ptr<IHttpClient> http_;  // shared: one HTTPS client serves all providers
};

}  // namespace podclass::providers::gemini
