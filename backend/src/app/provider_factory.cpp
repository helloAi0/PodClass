#include "app/provider_factory.hpp"

#include <vector>

#include "providers/fallback_llm_provider.hpp"
#include "providers/gemini/gemini_provider.hpp"
#include "providers/openai_compat/openai_compat_provider.hpp"
#include "transport/https_client.hpp"

#ifdef PODCLASS_WITH_SHERPA
#include "providers/sherpa/sherpa_stt_engine.hpp"
#include "providers/sherpa/sherpa_tts_engine.hpp"
#endif

namespace podclass::app {

std::shared_ptr<providers::IHttpClient> make_http_client(const config::Settings& settings) {
    transport::HttpsClientOptions options;
    options.proxy = settings.https_proxy;
    options.ca_cert_file = settings.ca_cert_file;
    return std::make_shared<transport::HttpsClient>(options);
}

LlmChain make_llm_chain(const config::Settings& settings,
                        std::shared_ptr<providers::IHttpClient> http) {
    std::vector<std::shared_ptr<providers::ILLMProvider>> chain;
    std::string names;
    if (!settings.gemini_api_key.empty()) {
        providers::gemini::GeminiConfig gemini;
        gemini.api_key = settings.gemini_api_key;
        gemini.model = settings.gemini_model;
        chain.push_back(std::make_shared<providers::gemini::GeminiProvider>(gemini, http));
        names += "gemini ";
    }
    if (!settings.groq_api_key.empty()) {
        providers::openai_compat::OpenAiCompatConfig groq;
        groq.api_key = settings.groq_api_key;
        groq.model = settings.groq_model;
        chain.push_back(
            std::make_shared<providers::openai_compat::OpenAiCompatProvider>(groq, http));
        names += "groq ";
    }
    if (!settings.local_llm_url.empty()) {
        providers::openai_compat::OpenAiCompatConfig local;
        local.provider_name = "local";
        local.base_url = settings.local_llm_url;
        local.require_api_key = false;
        local.model = settings.local_llm_model;
        chain.push_back(
            std::make_shared<providers::openai_compat::OpenAiCompatProvider>(local, http));
        names += "local ";
    }
    LlmChain out;
    if (chain.empty()) {
        return out;
    }
    names.pop_back();  // the trailing space
    out.description = chain.size() > 1 ? "provider chain (" + names + ")" : names;
    out.provider = std::make_shared<providers::FallbackLlmProvider>(std::move(chain));
    return out;
}

Result<std::unique_ptr<providers::ITTSEngine>> make_tts(const config::Settings& settings) {
#ifdef PODCLASS_WITH_SHERPA
    if (settings.tts_model_dir.empty()) {
        return Error{ErrorCode::InvalidArgument,
                     "PODCLASS_TTS_MODEL_DIR is not set. Download kokoro-multi-lang-v1_0 (see "
                     "docs/learning/phase-6-task-2.md) and point this setting at the unpacked folder."};
    }
    providers::SherpaTtsConfig config;
    config.model_dir = settings.tts_model_dir;
    config.lexicon = settings.tts_lexicon;
    // Hindi needs espeak-ng. Without it English still works and Hindi lessons stay text-only.
    if (auto phonemizer = providers::make_espeak_phonemizer(settings.espeak_path.empty() ? "espeak-ng"
                                                                                         : settings.espeak_path)) {
        config.phonemizer = std::move(phonemizer).value();
    } else if (!settings.espeak_path.empty()) {
        return phonemizer.error();  // the user named a program and it does not work: say so
    }
    return providers::make_sherpa_tts_engine(config);
#else
    (void)settings;
    return Error{ErrorCode::InvalidArgument,
                 "this build has no speech engine. Rebuild with -DPODCLASS_WITH_SHERPA=ON "
                 "-DSHERPA_ONNX_ROOT=<folder> (see docs/learning/phase-2-task-5.md)."};
#endif
}

Result<std::unique_ptr<providers::ISTTEngine>> make_stt(const config::Settings& settings) {
#ifdef PODCLASS_WITH_SHERPA
    if (settings.stt_model_dir.empty()) {
        return Error{ErrorCode::InvalidArgument, "PODCLASS_STT_MODEL_DIR is not set"};
    }
    providers::SherpaSttConfig config;
    config.model_dir = settings.stt_model_dir;
    return providers::make_sherpa_stt_engine(config);
#else
    (void)settings;
    return Error{ErrorCode::InvalidArgument, "this build has no speech engine (rebuild with -DPODCLASS_WITH_SHERPA=ON)"};
#endif
}

}  // namespace podclass::app
