// fake_llm_provider.hpp - ILLMProvider test double with scripted answers.
#pragma once

#include <deque>
#include <vector>

#include "providers/llm_provider.hpp"

namespace podclass::testing {

class FakeLlmProvider final : public providers::ILLMProvider {
public:
    void push_text(std::string text) {
        providers::LlmResponse r;
        r.text = std::move(text);
        r.model = "fake-model";
        r.finish_reason = "STOP";
        r.input_tokens = 100;
        r.output_tokens = 50;
        scripted_.push_back(std::move(r));
    }
    void push_error(Error error) { scripted_.push_back(std::move(error)); }

    [[nodiscard]] std::string_view name() const noexcept override { return "fake"; }
    [[nodiscard]] bool supports_images() const noexcept override { return sees; }
    bool sees = false;  // tests of vision features set this

    Result<providers::LlmResponse> complete(const providers::LlmRequest& request,
                                            std::stop_token token) override {
        requests.push_back(request);
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "fake: cancelled"};
        }
        if (scripted_.empty()) {
            return Error{ErrorCode::Internal, "fake: no scripted answer"};
        }
        auto next = std::move(scripted_.front());
        scripted_.pop_front();
        return next;
    }

    std::vector<providers::LlmRequest> requests;

private:
    std::deque<Result<providers::LlmResponse>> scripted_;
};

}  // namespace podclass::testing
