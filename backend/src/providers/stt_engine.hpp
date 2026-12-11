// stt_engine.hpp - ISTTEngine: spoken audio -> text. See docs/adr/0003-stt-engine-strategy.md.
//
// The transcript is ALWAYS shown to the student and can be edited before it is used as a question, so a
// recognition error never silently becomes a wrong question. Audio is processed and discarded: it is not stored.
#pragma once

#include <stop_token>
#include <string>
#include <string_view>

#include "audio/audio_clip.hpp"
#include "domain/result.hpp"

namespace podclass::providers {

struct SttRequest {
    audio::AudioClip audio;    // mono, 16000 Hz
    std::string language;      // "en", "hi" or empty (engine decides)
};

struct SttResult {
    std::string text;      // trimmed; empty when nothing intelligible was said
    std::string language;  // the language the engine used or detected, e.g. "en"
};

class ISTTEngine {
public:
    virtual ~ISTTEngine() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    // Languages this engine can transcribe right now ("en", "hi", ...).
    [[nodiscard]] virtual bool can_hear(std::string_view language) const noexcept { return language == "en"; }
    [[nodiscard]] virtual Result<SttResult> transcribe(const SttRequest& request, std::stop_token token) = 0;

protected:
    ISTTEngine() = default;
    ISTTEngine(const ISTTEngine&) = default;
    ISTTEngine& operator=(const ISTTEngine&) = default;
};

}  // namespace podclass::providers
