#include "providers/sherpa/sherpa_stt_engine.hpp"

#include <cstring>
#include <mutex>

#include "sherpa-onnx/c-api/c-api.h"

namespace podclass::providers {
namespace {

namespace fs = std::filesystem;

struct RecognizerDeleter {
    void operator()(const SherpaOnnxOfflineRecognizer* p) const noexcept { SherpaOnnxDestroyOfflineRecognizer(p); }
};
struct StreamDeleter {
    void operator()(const SherpaOnnxOfflineStream* p) const noexcept { SherpaOnnxDestroyOfflineStream(p); }
};
struct ResultDeleter {
    void operator()(const SherpaOnnxOfflineRecognizerResult* p) const noexcept { SherpaOnnxDestroyOfflineRecognizerResult(p); }
};

std::string trimmed(const char* text) {
    std::string s = text != nullptr ? text : "";
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

class SherpaSttEngine final : public ISTTEngine {
public:
    SherpaSttEngine(std::unique_ptr<const SherpaOnnxOfflineRecognizer, RecognizerDeleter> recognizer, bool english_only)
        : recognizer_(std::move(recognizer)), english_only_(english_only) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "sherpa-whisper"; }
    [[nodiscard]] bool can_hear(std::string_view language) const noexcept override {
        return language == "en" || (!english_only_ && language == "hi");
    }

    Result<SttResult> transcribe(const SttRequest& request, std::stop_token token) override {
        if (token.stop_requested()) return Error{ErrorCode::Cancelled, "cancelled before transcribing"};
        if (request.audio.sample_rate != 16000 || request.audio.samples.empty()) {
            return Error{ErrorCode::InvalidArgument, "speech audio must be 16 kHz and not empty"};
        }
        // One recognizer, one request at a time: Whisper on a CPU is the slow part anyway.
        const std::lock_guard lock(mutex_);
        std::unique_ptr<const SherpaOnnxOfflineStream, StreamDeleter> stream(SherpaOnnxCreateOfflineStream(recognizer_.get()));
        if (!stream) return Error{ErrorCode::Internal, "cannot start a transcription"};
        SherpaOnnxAcceptWaveformOffline(stream.get(), request.audio.sample_rate, request.audio.samples.data(),
                                        static_cast<int32_t>(request.audio.samples.size()));
        SherpaOnnxDecodeOfflineStream(recognizer_.get(), stream.get());  // cannot be interrupted midway
        if (token.stop_requested()) return Error{ErrorCode::Cancelled, "cancelled while transcribing"};
        std::unique_ptr<const SherpaOnnxOfflineRecognizerResult, ResultDeleter> result(SherpaOnnxGetOfflineStreamResult(stream.get()));
        if (!result) return Error{ErrorCode::Internal, "the transcription produced no result"};
        SttResult out;
        out.text = trimmed(result->text);
        out.language = english_only_ ? "en" : (request.language.empty() ? trimmed(result->lang) : request.language);
        return out;
    }

private:
    std::unique_ptr<const SherpaOnnxOfflineRecognizer, RecognizerDeleter> recognizer_;
    bool english_only_;
    std::mutex mutex_;
};

// Finds "<prefix>-encoder.int8.onnx" (preferred: smaller and faster) or "<prefix>-encoder.onnx" etc.
fs::path find_file(const fs::path& dir, const std::string& suffix_int8, const std::string& suffix_plain) {
    std::error_code ec;
    fs::path plain;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const auto name = entry.path().filename().string();
        const auto ends = [&](const std::string& s) { return name.size() >= s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0; };
        if (ends(suffix_int8)) return entry.path();
        if (ends(suffix_plain)) plain = entry.path();
    }
    return plain;
}

}  // namespace

Result<std::unique_ptr<ISTTEngine>> make_sherpa_stt_engine(const SherpaSttConfig& config) {
    std::error_code ec;
    if (!fs::is_directory(config.model_dir, ec)) {
        return Error{ErrorCode::ProviderUnavailable, "speech-to-text model folder not found: " + config.model_dir.string()};
    }
    const fs::path encoder = find_file(config.model_dir, "-encoder.int8.onnx", "-encoder.onnx");
    const fs::path decoder = find_file(config.model_dir, "-decoder.int8.onnx", "-decoder.onnx");
    const fs::path tokens = find_file(config.model_dir, "-tokens.txt", "-tokens.txt");
    if (encoder.empty() || decoder.empty() || tokens.empty()) {
        return Error{ErrorCode::ProviderUnavailable,
                     "the folder " + config.model_dir.string() +
                         " does not look like a sherpa-onnx Whisper model (needs *-encoder.onnx, *-decoder.onnx, *-tokens.txt)"};
    }
    const std::string base = encoder.filename().string();
    const bool english_only = base.find(".en-") != std::string::npos || base.find(".en.") != std::string::npos;

    const std::string encoder_s = encoder.string();
    const std::string decoder_s = decoder.string();
    const std::string tokens_s = tokens.string();

    SherpaOnnxOfflineRecognizerConfig c;
    std::memset(&c, 0, sizeof(c));
    c.feat_config.sample_rate = 16000;
    c.feat_config.feature_dim = 80;
    c.model_config.whisper.encoder = encoder_s.c_str();
    c.model_config.whisper.decoder = decoder_s.c_str();
    c.model_config.whisper.language = english_only ? "en" : "";  // multilingual models detect the language
    c.model_config.whisper.task = "transcribe";
    c.model_config.whisper.tail_paddings = -1;
    c.model_config.tokens = tokens_s.c_str();
    c.model_config.num_threads = config.num_threads;
    c.model_config.provider = "cpu";
    c.decoding_method = "greedy_search";

    std::unique_ptr<const SherpaOnnxOfflineRecognizer, RecognizerDeleter> recognizer(SherpaOnnxCreateOfflineRecognizer(&c));
    if (!recognizer) {
        return Error{ErrorCode::ProviderUnavailable, "sherpa-onnx could not load the speech-to-text model in " + config.model_dir.string()};
    }
    return std::unique_ptr<ISTTEngine>(new SherpaSttEngine(std::move(recognizer), english_only));
}

}  // namespace podclass::providers
