#include "providers/sherpa/sherpa_tts_engine.hpp"

#include <cmath>
#include <cstdint>
#include <vector>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

#include "domain/voice.hpp"
#include "sherpa-onnx/c-api/c-api.h"

namespace podclass::providers {
namespace {

// RAII owner of the C handle: the C API needs an explicit Destroy call.
struct TtsDeleter {
    void operator()(const SherpaOnnxOfflineTts* p) const noexcept {
        SherpaOnnxDestroyOfflineTts(p);
    }
};
struct AudioDeleter {
    void operator()(const SherpaOnnxGeneratedAudio* p) const noexcept {
        SherpaOnnxDestroyOfflineTtsGeneratedAudio(p);
    }
};

// Called by sherpa-onnx after each chunk. Returning 0 stops generation.
int32_t progress_callback(const float* /*samples*/, int32_t /*n*/, float /*progress*/, void* arg) {
    const auto* token = static_cast<const std::stop_token*>(arg);
    return token->stop_requested() ? 0 : 1;
}

class SherpaTtsEngine final : public ITTSEngine {
public:
    SherpaTtsEngine(std::unique_ptr<const SherpaOnnxOfflineTts, TtsDeleter> tts, int speakers,
                    std::shared_ptr<IPhonemizer> phonemizer)
        : tts_(std::move(tts)), speakers_(speakers), phonemizer_(std::move(phonemizer)) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "sherpa-onnx/kokoro-multi-lang"; }

    [[nodiscard]] bool can_speak(std::string_view language) const noexcept override {
        if (language == "en") return true;
        return (language == "hi" || language == "hinglish") && phonemizer_ != nullptr;
    }

    Result<audio::AudioClip> synthesize(const TtsRequest& request, std::stop_token token) override {
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "speech generation was cancelled"};
        }
        if (request.text.empty()) {
            return Error{ErrorCode::InvalidArgument, "there is no text to speak"};
        }
        if (!can_speak(request.language)) {
            return Error{ErrorCode::InvalidArgument,
                         "no installed voice for language '" + request.language +
                             "' (Hindi needs espeak-ng; see PODCLASS_ESPEAK_PATH)"};
        }
        if (request.speaker_id < 0 || request.speaker_id >= speakers_) {
            return Error{ErrorCode::InvalidArgument,
                         "speaker_id must be 0.." + std::to_string(speakers_ - 1)};
        }
        if (!(request.speed >= 0.5F && request.speed <= 2.0F)) {
            return Error{ErrorCode::InvalidArgument, "speed must be between 0.5 and 2.0"};
        }

        SherpaOnnxGenerationConfig cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.silence_scale = 0.2F;
        cfg.speed = request.speed;
        cfg.sid = request.speaker_id;

        // Hindi and Hinglish: espeak-ng turns the text into phonemes first (one string per sentence),
        // the engine gets them as codepoints. English goes through the lexicon as before.
        std::vector<std::int32_t> codepoints;
        std::vector<std::int32_t> lengths;
        if (request.language != "en") {
            auto sentences = phonemizer_->to_ipa("hi", request.text, token);
            if (!sentences) return sentences.error();
            for (const auto& sentence : *sentences) {
                const auto cps = utf8_to_codepoints(sentence);
                if (cps.empty()) continue;
                codepoints.insert(codepoints.end(), cps.begin(), cps.end());
                lengths.push_back(static_cast<std::int32_t>(cps.size()));
            }
            if (lengths.empty()) {
                return Error{ErrorCode::ProviderUnavailable, "espeak-ng produced no phonemes for this text"};
            }
            cfg.phoneme_codepoints = codepoints.data();
            cfg.phoneme_codepoints_lens = lengths.data();
            cfg.phoneme_codepoints_num_sentences = static_cast<std::int32_t>(lengths.size());
        }

        // One generation at a time: the C API does not promise thread safety.
        const std::lock_guard lock(mutex_);
        const char* text = request.language == "en" ? request.text.c_str() : "";
        const std::unique_ptr<const SherpaOnnxGeneratedAudio, AudioDeleter> audio(
            SherpaOnnxOfflineTtsGenerateWithConfig(tts_.get(), text, &cfg, &progress_callback, &token));
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "speech generation was cancelled"};
        }
        if (!audio || audio->n <= 0 || audio->sample_rate <= 0) {
            return Error{ErrorCode::ProviderUnavailable,
                         "the speech engine produced no audio for this text"};
        }
        audio::AudioClip clip;
        clip.sample_rate = audio->sample_rate;
        clip.samples.assign(audio->samples, audio->samples + audio->n);
        return clip;
    }

private:
    std::unique_ptr<const SherpaOnnxOfflineTts, TtsDeleter> tts_;
    int speakers_;
    std::shared_ptr<IPhonemizer> phonemizer_;
    std::mutex mutex_;
};

}  // namespace

Result<std::unique_ptr<ITTSEngine>> make_sherpa_tts_engine(const SherpaTtsConfig& config) {
    namespace fs = std::filesystem;
    const fs::path model = config.model_dir / "model.onnx";
    const fs::path voices = config.model_dir / "voices.bin";
    const fs::path tokens = config.model_dir / "tokens.txt";
    for (const auto& f : {model, voices, tokens}) {
        if (!fs::is_regular_file(f)) {
            return Error{ErrorCode::ProviderUnavailable,
                         "speech model file not found: " + f.string() +
                             " (set PODCLASS_TTS_MODEL_DIR to the unpacked kokoro folder)"};
        }
    }
    fs::path lexicon = config.lexicon;
    for (const char* name : {"lexicon-us-en.txt", "lexicon-en-us.txt"}) {  // v1.0 package / older name
        if (lexicon.empty() && fs::is_regular_file(config.model_dir / name)) lexicon = config.model_dir / name;
    }
    // sherpa-onnx 2.x no longer phonemises with espeak-ng; Kokoro needs a
    // lexicon (found by experiment, Task 5): without it every request fails.
    if (lexicon.empty()) {
        return Error{ErrorCode::ProviderUnavailable,
                     "no lexicon: lexicon-us-en.txt should be in the model folder, or set "
                     "PODCLASS_TTS_LEXICON"};
    }
    if (!fs::is_regular_file(lexicon)) {
        return Error{ErrorCode::ProviderUnavailable, "lexicon file not found: " + lexicon.string()};
    }

    // The C API takes const char*; keep the strings alive until Create returns.
    const std::string model_s = model.string();
    const std::string voices_s = voices.string();
    const std::string tokens_s = tokens.string();
    const std::string lexicon_s = lexicon.string();

    SherpaOnnxOfflineTtsConfig c;
    std::memset(&c, 0, sizeof(c));
    c.model.kokoro.model = model_s.c_str();
    c.model.kokoro.voices = voices_s.c_str();
    c.model.kokoro.tokens = tokens_s.c_str();
    c.model.kokoro.lexicon = lexicon_s.c_str();
    c.model.num_threads = config.num_threads;
    c.model.debug = 0;
    c.model.provider = "cpu";

    std::unique_ptr<const SherpaOnnxOfflineTts, TtsDeleter> tts(SherpaOnnxCreateOfflineTts(&c));
    if (!tts) {
        return Error{ErrorCode::ProviderUnavailable,
                     "sherpa-onnx could not load the model in " + config.model_dir.string()};
    }
    const int speakers = SherpaOnnxOfflineTtsNumSpeakers(tts.get());
    if (speakers != kVoiceEngineSpeakers) {
        return Error{ErrorCode::ProviderUnavailable,
                     "the speech model has " + std::to_string(speakers) + " voices but the voice library needs the " +
                         std::to_string(kVoiceEngineSpeakers) +
                         "-voice Kokoro v1.0 package (kokoro-multi-lang-v1_0). The older kokoro-en-v0_19 is no "
                         "longer supported (ADR 0007)."};
    }
    return std::unique_ptr<ITTSEngine>(new SherpaTtsEngine(std::move(tts), speakers, config.phonemizer));
}

}  // namespace podclass::providers
