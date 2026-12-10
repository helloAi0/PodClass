#include "services/voice_preview.hpp"

#include "audio/wav_writer.hpp"
#include "domain/voice.hpp"

namespace podclass::services {

Result<VoicePreview> VoicePreviewService::preview(std::string_view voice_id, std::stop_token token) {
    const Voice* voice = VoiceLibrary::find(voice_id);
    if (voice == nullptr) {
        return Error{ErrorCode::NotFound, "no such voice"};
    }
    if (tts_ == nullptr || !tts_->can_speak(voice->language)) {
        return Error{ErrorCode::ProviderUnavailable,
                     "this server cannot speak " + std::string(voice->language == "hi" ? "Hindi" : "that language") +
                         " right now"};
    }
    const std::lock_guard lock(mutex_);
    if (const auto it = cache_.find(voice->id); it != cache_.end()) {
        return it->second;
    }
    providers::TtsRequest request;
    request.text = std::string(voice->sample_text);
    request.language = std::string(voice->language);
    request.speaker_id = voice->speaker_id;
    request.speed = voice->default_speed;
    auto clip = tts_->synthesize(request, token);
    if (!clip) {
        return clip.error();
    }
    auto wav = audio::encode_wav_pcm16(*clip);
    if (!wav) {
        return wav.error();
    }
    auto put = audio_->put(*wav, ".wav");
    if (!put) {
        return put.error();
    }
    VoicePreview result{put->hash, static_cast<int>(clip->duration_seconds() * 1000.0)};
    cache_.emplace(std::string(voice->id), result);
    return result;
}

}  // namespace podclass::services
