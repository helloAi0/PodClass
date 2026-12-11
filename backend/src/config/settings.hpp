// settings.hpp - backend settings from environment variables and an optional
// .env file. Secrets live ONLY here, on the backend (SECURITY_AND_PRIVACY.md §6).
//
// Precedence: a real environment variable wins over the same key in .env, so
// CI and hosting platforms can override a developer's local file.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "domain/result.hpp"

namespace podclass::config {

using EnvLookup = std::function<std::optional<std::string>(std::string_view name)>;

// Parses .env text: KEY=VALUE lines, '#' comments, blank lines, optional
// "export " prefix, optional single or double quotes around the value.
// Malformed lines are reported with their line number (never their value,
// which may be a secret).
[[nodiscard]] Result<std::map<std::string, std::string>> parse_dotenv(std::string_view text);

// Reads and parses a .env file. A missing file is not an error (empty map).
[[nodiscard]] Result<std::map<std::string, std::string>> load_dotenv_file(
    const std::filesystem::path& path);

// Lookup backed by the real process environment (portable, no MSVC getenv warning).
[[nodiscard]] EnvLookup process_environment();

// Lookup that checks `primary` first, then the .env values.
[[nodiscard]] EnvLookup layered(EnvLookup primary, std::map<std::string, std::string> dotenv);

struct Settings {
    std::string gemini_api_key;  // GEMINI_API_KEY (required for Gemini)
    std::string gemini_model;
    std::string groq_api_key;   // GROQ_API_KEY (optional fallback)
    std::string groq_model;     // PODCLASS_GROQ_MODEL
    std::string local_llm_url;  // PODCLASS_LOCAL_LLM_URL, e.g. http://127.0.0.1:8080/v1 (optional)
    std::string local_llm_model;    // PODCLASS_LOCAL_LLM_MODEL (optional)                //
                                    // PODCLASS_GEMINI_MODEL (default below)
    std::string stt_model_dir;      // PODCLASS_STT_MODEL_DIR: unpacked sherpa-onnx Whisper folder (optional)
    std::string tts_model_dir;      // PODCLASS_TTS_MODEL_DIR: unpacked kokoro folder (optional)
    std::string data_dir = "data";  // PODCLASS_DATA_DIR: database + audio files (server)
    std::string tts_lexicon;        // PODCLASS_TTS_LEXICON: lexicon file (optional)
    std::string espeak_path;        // PODCLASS_ESPEAK_PATH: espeak-ng program for Hindi (default: "espeak-ng" on PATH)
    std::optional<std::string> https_proxy;  // HTTPS_PROXY / https_proxy (optional)
    std::string ca_cert_file;                // PODCLASS_CA_CERT_FILE (optional extra CA bundle)

    // For logs and the CLI: never prints the key, only whether it is set.
    [[nodiscard]] std::string describe() const;
};

inline constexpr std::string_view kDefaultGeminiModel = "gemini-3.5-flash";
inline constexpr std::string_view kDefaultGroqModel = "openai/gpt-oss-120b";

[[nodiscard]] Settings load_settings(const EnvLookup& env);

}  // namespace podclass::config
