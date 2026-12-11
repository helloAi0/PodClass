#include "providers/fallback_llm_provider.hpp"

#include <utility>

namespace podclass::providers {
namespace {

bool worth_trying_next(ErrorCode code) {
    return code == ErrorCode::RateLimited || code == ErrorCode::ProviderUnavailable ||
           code == ErrorCode::Timeout;
}

}  // namespace

FallbackLlmProvider::FallbackLlmProvider(std::vector<std::shared_ptr<ILLMProvider>> chain)
    : chain_(std::move(chain)) {}

bool FallbackLlmProvider::supports_images() const noexcept {
    for (const auto& provider : chain_) {
        if (provider->supports_images()) return true;
    }
    return false;
}

Result<LlmResponse> FallbackLlmProvider::complete(const LlmRequest& request,
                                                  std::stop_token token) {
    if (chain_.empty()) {
        return Error{ErrorCode::ProviderUnavailable, "no LLM providers are configured"};
    }
    std::string trail;  // "gemini: ...; groq: ..." shown if everything fails
    ErrorCode last_code = ErrorCode::ProviderUnavailable;
    if (!request.images.empty() && !supports_images()) {
        return Error{ErrorCode::ProviderUnavailable, "no configured provider can read images (Gemini can)"};
    }
    for (const auto& provider : chain_) {
        if (!request.images.empty() && !provider->supports_images()) continue;  // a text-only model cannot see
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "cancelled between providers"};
        }
        auto result = provider->complete(request, token);
        if (result) {
            const std::lock_guard lock(mutex_);
            last_used_ = std::string(provider->name());
            return result;
        }
        const Error& error = result.error();
        if (!worth_trying_next(error.code)) {
            return result;
        }
        last_code = error.code;
        trail += (trail.empty() ? "" : "; ") + std::string(provider->name()) + ": " + error.message;
    }
    return Error{last_code, "all providers failed: " + trail};
}

std::string FallbackLlmProvider::last_used() const {
    const std::lock_guard lock(mutex_);
    return last_used_;
}

}  // namespace podclass::providers
