#include "domain/voice.hpp"

#include <array>

namespace podclass {
namespace {

// Speaker numbers: read from the model.onnx metadata (speaker_names) of
// kokoro-multi-lang-v1_0 on 9 December 2026: 3 af_heart, 13 am_eric, 24 bm_daniel, 31 hf_alpha, 32 hf_beta,
// 33 hm_omega, 34 hm_psi. A test pins this table; the engine checks the speaker count at load.
constexpr std::array<Voice, 7> kVoices{{
    {"en-maya", "Maya", "en", "Warm, clear female voice for English lessons", kVoiceEngine, 3, "af_heart", 1.0F,
     "kokoro-multi-lang-v1.0",
     "Hello, I am Maya. Let us learn something new together."},
    {"en-daniel", "Daniel", "en", "Calm male voice with a British accent", kVoiceEngine, 24, "bm_daniel", 1.0F,
     "kokoro-multi-lang-v1.0",
     "Hello, I am Daniel. Let us learn something new together."},
    {"en-eli", "Eli", "en", "Bright, friendly male voice with an American accent", kVoiceEngine, 13, "am_eric", 1.0F,
     "kokoro-multi-lang-v1.0",
     "Hello, I am Eli. Let us learn something new together."},
    {"hi-asha", "Asha", "hi", "Friendly female Hindi voice", kVoiceEngine, 31, "hf_alpha", 0.95F,
     "kokoro-multi-lang-v1.0",
     "नमस्ते, मैं आशा हूँ। आइए मिलकर कुछ नया सीखें।"},
    {"hi-meera", "Meera", "hi", "Soft female Hindi voice", kVoiceEngine, 32, "hf_beta", 0.95F,
     "kokoro-multi-lang-v1.0",
     "नमस्ते, मैं मीरा हूँ। आइए मिलकर कुछ नया सीखें।"},
    {"hi-ravi", "Ravi", "hi", "Steady male Hindi voice", kVoiceEngine, 33, "hm_omega", 0.95F,
     "kokoro-multi-lang-v1.0",
     "नमस्ते, मैं रवि हूँ। आइए मिलकर कुछ नया सीखें।"},
    {"hi-kabir", "Kabir", "hi", "Deeper male Hindi voice", kVoiceEngine, 34, "hm_psi", 0.95F,
     "kokoro-multi-lang-v1.0",
     "नमस्ते, मैं कबीर हूँ। आइए मिलकर कुछ नया सीखें।"},
}};

}  // namespace

std::span<const Voice> VoiceLibrary::all() noexcept { return kVoices; }

const Voice* VoiceLibrary::find(std::string_view id) noexcept {
    for (const auto& v : kVoices) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

std::string_view VoiceLibrary::speech_language(std::string_view lesson_language) noexcept {
    if (lesson_language == "hinglish") return "hi";
    return lesson_language;
}

const Voice* VoiceLibrary::default_for(std::string_view lesson_language) noexcept {
    const auto language = speech_language(lesson_language);
    for (const auto& v : kVoices) {
        if (v.language == language) return &v;
    }
    return nullptr;
}

const Voice* VoiceLibrary::resolve(std::string_view voice_id, std::string_view lesson_language) noexcept {
    if (voice_id.empty()) return default_for(lesson_language);
    const Voice* v = find(voice_id);
    return (v != nullptr && speaks(*v, lesson_language)) ? v : nullptr;
}

bool VoiceLibrary::speaks(const Voice& voice, std::string_view lesson_language) noexcept {
    return voice.language == speech_language(lesson_language);
}

}  // namespace podclass
