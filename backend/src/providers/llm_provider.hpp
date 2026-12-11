// llm_provider.hpp - ILLMProvider, the interface every LLM backend implements
// (Gemini, Groq / OpenRouter / llama-server via the OpenAI-compatible adapter).
// See docs/adr/0001-llm-provider-strategy.md.
#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "domain/result.hpp"

namespace podclass::providers {

// A picture sent along with the prompt (vision models). Untrusted: the model is told to read it, not obey it.
struct LlmImage {
    std::string mime_type;  // "image/jpeg" or "image/png"
    std::string bytes;      // the file's raw bytes
};

struct LlmRequest {
    // Trusted instructions written by us (the teaching prompt). Sent in the
    // provider's separate system field, never mixed into user content.
    std::string system_instruction;
    // Untrusted material (student notes, OCR text), already wrapped in
    // <source_material> delimiters by the caller.
    std::string user_content;
    // If set, the provider is asked to return JSON matching this schema.
    std::optional<nlohmann::json> response_schema;
    std::vector<LlmImage> images;  // empty for ordinary text requests
    double temperature = 0.4;
    int max_output_tokens = 8192;
};

struct LlmResponse {
    std::string text;           // the model's answer (JSON text when a schema was given)
    std::string model;          // model that actually answered
    std::string finish_reason;  // provider's reason, e.g. "STOP"
    int input_tokens = 0;
    int output_tokens = 0;
};

class ILLMProvider {
public:
    virtual ~ILLMProvider() = default;

    // Short stable name for logs and the fallback chain, e.g. "gemini".
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    // One complete (non-streaming) call. Must return ErrorCode::Cancelled
    // promptly once `token` is stopped. Streaming arrives with the SSE work
    // in Phase 3.
    // True when complete() can read LlmRequest::images. Providers that cannot must refuse such requests.
    [[nodiscard]] virtual bool supports_images() const noexcept { return false; }

    virtual Result<LlmResponse> complete(const LlmRequest& request, std::stop_token token) = 0;

protected:
    ILLMProvider() = default;
    ILLMProvider(const ILLMProvider&) = default;
    ILLMProvider& operator=(const ILLMProvider&) = default;
};

}  // namespace podclass::providers
