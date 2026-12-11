// fallback_llm_provider.hpp - tries providers in order until one answers.
//
// Moves on only for failures another provider could plausibly fix:
//   RateLimited, ProviderUnavailable, Timeout.
// Stops immediately for Cancelled (the student interrupted), InvalidArgument
// (our request is wrong; every provider would reject it), ContentBlocked and
// ParseError (returned as-is so the caller decides, e.g. repair).
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "providers/llm_provider.hpp"

namespace podclass::providers {

class FallbackLlmProvider final : public ILLMProvider {
public:
    explicit FallbackLlmProvider(std::vector<std::shared_ptr<ILLMProvider>> chain);

    [[nodiscard]] std::string_view name() const noexcept override { return "fallback"; }
    [[nodiscard]] bool supports_images() const noexcept override;
    Result<LlmResponse> complete(const LlmRequest& request, std::stop_token token) override;

    // Name of the provider that answered last (for logs / UI), empty before any success.
    [[nodiscard]] std::string last_used() const;

private:
    std::vector<std::shared_ptr<ILLMProvider>> chain_;
    mutable std::mutex mutex_;
    std::string last_used_;
};

}  // namespace podclass::providers
