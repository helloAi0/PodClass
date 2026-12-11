// provider_factory.hpp - the composition root's helpers: turn Settings into real
// providers. Shared by podclass-cli and podclass_server so both build the same
// Gemini -> Groq -> local chain and the same offline voice.
#pragma once

#include <memory>
#include <string>

#include "config/settings.hpp"
#include "domain/result.hpp"
#include "providers/http_client.hpp"
#include "providers/llm_provider.hpp"
#include "providers/stt_engine.hpp"
#include "providers/tts_engine.hpp"

namespace podclass::app {

struct LlmChain {
    std::shared_ptr<providers::ILLMProvider> provider;  // null when nothing is configured
    std::string description;                            // e.g. "provider chain (gemini groq )"
};

// Real HTTPS client honouring HTTPS_PROXY and PODCLASS_CA_CERT_FILE.
[[nodiscard]] std::shared_ptr<providers::IHttpClient> make_http_client(
    const config::Settings& settings);

// Gemini (free default) -> Groq (free fallback) -> local llama-server, using
// whichever are configured. `provider` is null if none is.
[[nodiscard]] LlmChain make_llm_chain(const config::Settings& settings,
                                      std::shared_ptr<providers::IHttpClient> http);

// The offline voice (sherpa-onnx + Kokoro). Errors say exactly what is missing
// (build option, model folder, lexicon).
[[nodiscard]] Result<std::unique_ptr<providers::ITTSEngine>> make_tts(
    const config::Settings& settings);

// Offline speech-to-text (sherpa-onnx Whisper). Errors say what is missing.
[[nodiscard]] Result<std::unique_ptr<providers::ISTTEngine>> make_stt(const config::Settings& settings);

}  // namespace podclass::app
