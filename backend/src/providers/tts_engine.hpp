// tts_engine.hpp - ITTSEngine, the interface every text-to-speech backend
// implements (sherpa-onnx now; Gemini TTS optional later). See ADR 0002.
//
// Only ORIGINAL synthetic voices and consented voice datasets are allowed
// (SECURITY_AND_PRIVACY.md). There is deliberately no "clone a voice from this
// audio" parameter on this interface.
#pragma once

#include <stop_token>
#include <string>
#include <string_view>

#include "audio/audio_clip.hpp"
#include "domain/result.hpp"

namespace podclass::providers {

struct TtsRequest {
    std::string text;      // plain spoken words (a Segment's spoken_text)
    std::string language;  // "en" | "hi" | "hinglish"
    int speaker_id = 0;    // engine-specific voice index (the Voice Library maps persona -> number)
    float speed = 1.0F;    // 1.0 normal; >1 faster
};

class ITTSEngine {
public:
    virtual ~ITTSEngine() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    // Can this engine speak a lesson written in `language` ("en" | "hi" | "hinglish") right now?
    // The voice list uses it to grey out voices; a lesson in a language it cannot speak stays text-only.
    [[nodiscard]] virtual bool can_speak(std::string_view language) const noexcept {
        return language == "en";
    }

    // Renders one piece of text to audio. Must return ErrorCode::Cancelled
    // promptly once `token` is stopped (the interrupt feature depends on it).
    virtual Result<audio::AudioClip> synthesize(const TtsRequest& request,
                                                std::stop_token token) = 0;

protected:
    ITTSEngine() = default;
    ITTSEngine(const ITTSEngine&) = default;
    ITTSEngine& operator=(const ITTSEngine&) = default;
};

}  // namespace podclass::providers
