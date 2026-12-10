// voice_preview.hpp - "hear this voice": a short fixed sentence spoken by one persona.
//
// The sentence comes from the voice library (never from the student), is spoken once, stored in the
// audio store like any lesson audio and remembered, so pressing Preview again costs nothing.
#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <string_view>

#include "domain/result.hpp"
#include "providers/tts_engine.hpp"
#include "storage/audio_store.hpp"

namespace podclass::services {

struct VoicePreview {
    std::string audio_hash;
    int duration_ms = 0;
};

class VoicePreviewService {
public:
    VoicePreviewService(std::shared_ptr<providers::ITTSEngine> tts, std::shared_ptr<storage::AudioStore> audio)
        : tts_(std::move(tts)), audio_(std::move(audio)) {}

    // Errors: NotFound (no such voice), ProviderUnavailable (no engine, or it cannot speak that language
    // here, e.g. Hindi without espeak-ng), or whatever the engine reports.
    [[nodiscard]] Result<VoicePreview> preview(std::string_view voice_id, std::stop_token token);

private:
    std::shared_ptr<providers::ITTSEngine> tts_;
    std::shared_ptr<storage::AudioStore> audio_;
    std::mutex mutex_;  // one preview at a time; also guards the cache
    std::map<std::string, VoicePreview, std::less<>> cache_;
};

}  // namespace podclass::services
