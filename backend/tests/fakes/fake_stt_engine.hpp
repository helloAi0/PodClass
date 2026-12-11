// fake_stt_engine.hpp - ISTTEngine test double.
#pragma once

#include "providers/stt_engine.hpp"

namespace podclass::testing {

class FakeSttEngine final : public providers::ISTTEngine {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "fake-stt"; }
    [[nodiscard]] bool can_hear(std::string_view language) const noexcept override { return language == "en" || (hindi && language == "hi"); }
    Result<providers::SttResult> transcribe(const providers::SttRequest& request, std::stop_token token) override {
        last = request;
        if (token.stop_requested()) return Error{ErrorCode::Cancelled, "cancelled"};
        if (fail) return Error{ErrorCode::ProviderUnavailable, "model crashed"};
        return providers::SttResult{answer, request.language.empty() ? "en" : request.language};
    }
    std::string answer = "what is ohm's law";
    bool fail = false;
    bool hindi = false;
    providers::SttRequest last;
};

}  // namespace podclass::testing
