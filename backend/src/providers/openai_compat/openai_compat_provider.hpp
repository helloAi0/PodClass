// openai_compat_provider.hpp - ILLMProvider for any "OpenAI-compatible"
// chat-completions API: Groq, OpenRouter, and local llama-server (ADR 0001).
// POST {base_url}/chat/completions with "Authorization: Bearer <key>".
#pragma once

#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

#include "providers/http_client.hpp"
#include "providers/llm_provider.hpp"

namespace podclass::providers::openai_compat {

struct OpenAiCompatConfig {
    std::string provider_name = "groq";  // for logs and fallback messages
    std::string base_url = "https://api.groq.com/openai/v1";
    std::string api_key;          // from GROQ_API_KEY; never logged
    bool require_api_key = true;  // false for a local llama-server
    // Free-tier model that supports strict structured output (Groq docs, 2026-12-06).
    std::string model = "openai/gpt-oss-120b";
};

// Strict structured-output modes need every object closed (additionalProperties
// false) and every property required, and reject length keywords. This copy of
// the schema meets those rules; our own validator still enforces the originals.
[[nodiscard]] nlohmann::json make_strict_schema(nlohmann::json schema);

[[nodiscard]] nlohmann::json build_request_body(const OpenAiCompatConfig& config,
                                                const LlmRequest& request);

[[nodiscard]] Result<LlmResponse> parse_response(int http_status, std::string_view body,
                                                 std::string_view provider_name,
                                                 std::string_view requested_model);

class OpenAiCompatProvider final : public ILLMProvider {
public:
    OpenAiCompatProvider(OpenAiCompatConfig config, std::shared_ptr<IHttpClient> http);

    [[nodiscard]] std::string_view name() const noexcept override { return config_.provider_name; }
    Result<LlmResponse> complete(const LlmRequest& request, std::stop_token token) override;

private:
    OpenAiCompatConfig config_;
    std::shared_ptr<IHttpClient> http_;
};

}  // namespace podclass::providers::openai_compat
