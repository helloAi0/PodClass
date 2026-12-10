// fake_tts_engine.hpp - ITTSEngine test double: a sine tone whose length is
// proportional to the text, so tests need no model files.
#pragma once

#include <cmath>
#include <deque>
#include <vector>

#include "providers/tts_engine.hpp"

namespace podclass::testing {

class FakeTtsEngine final : public providers::ITTSEngine {
public:
    static constexpr int kSampleRate = 16000;

    void push_error(Error error) { errors_.push_back(std::move(error)); }

    [[nodiscard]] std::string_view name() const noexcept override { return "fake-tts"; }

    // English only, like an engine without espeak-ng; tests that need Hindi set this.
    bool speaks_hindi = false;
    [[nodiscard]] bool can_speak(std::string_view language) const noexcept override {
        return language == "en" || (speaks_hindi && (language == "hi" || language == "hinglish"));
    }

    Result<audio::AudioClip> synthesize(const providers::TtsRequest& request,
                                        std::stop_token token) override {
        requests.push_back(request);
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "fake tts: cancelled"};
        }
        if (!errors_.empty()) {
            auto e = std::move(errors_.front());
            errors_.pop_front();
            return e;
        }
        audio::AudioClip clip;
        clip.sample_rate = kSampleRate;
        // 10 ms of tone per character.
        const std::size_t n = request.text.size() * (kSampleRate / 100);
        clip.samples.resize(n);
        for (std::size_t i = 0; i < n; ++i) {
            clip.samples[i] = 0.5F * std::sin(0.05F * static_cast<float>(i));
        }
        return clip;
    }

    std::vector<providers::TtsRequest> requests;

private:
    std::deque<Error> errors_;
};

}  // namespace podclass::testing
