#include "config/settings.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

#include "util/text.hpp"

namespace podclass::config {
namespace {

bool valid_key(std::string_view key) {
    if (key.empty()) {
        return false;
    }
    for (const char c : key) {
        const bool ok =
            (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) {
            return false;
        }
    }
    return !(key.front() >= '0' && key.front() <= '9');
}

std::optional<std::string> non_empty(const EnvLookup& env, std::string_view name) {
    auto value = env(name);
    if (value && !value->empty()) {
        return value;
    }
    return std::nullopt;
}

}  // namespace

Result<std::map<std::string, std::string>> parse_dotenv(std::string_view text) {
    std::map<std::string, std::string> out;
    std::size_t line_no = 0;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const auto eol = text.find('\n', pos);
        std::string_view line =
            text.substr(pos, eol == std::string_view::npos ? std::string_view::npos : eol - pos);
        pos = eol == std::string_view::npos ? text.size() + 1 : eol + 1;
        ++line_no;

        line = text::trim(line);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (line.starts_with("export ")) {
            line = text::trim(line.substr(7));
        }
        const auto eq = line.find('=');
        if (eq == std::string_view::npos) {
            return Error{ErrorCode::InvalidArgument,
                         ".env line " + std::to_string(line_no) + ": expected KEY=VALUE"};
        }
        const auto key = text::trim(line.substr(0, eq));
        auto value = text::trim(line.substr(eq + 1));
        if (!valid_key(key)) {
            return Error{ErrorCode::InvalidArgument,
                         ".env line " + std::to_string(line_no) + ": invalid key name"};
        }
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
            value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        } else if (const auto hash = value.find(" #"); hash != std::string_view::npos) {
            value = text::trim(value.substr(0, hash));  // inline comment after unquoted value
        }
        out[std::string(key)] = std::string(value);
    }
    return out;
}

Result<std::map<std::string, std::string>> load_dotenv_file(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::map<std::string, std::string>{};
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{ErrorCode::InvalidArgument, "cannot read " + path.string()};
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    if (content.starts_with("\xEF\xBB\xBF")) {
        content.erase(0, 3);  // UTF-8 BOM written by some Windows editors
    }
    return parse_dotenv(content);
}

EnvLookup process_environment() {
    return [](std::string_view name) -> std::optional<std::string> {
        const std::string key(name);
#ifdef _MSC_VER
        // getenv() is flagged as unsafe by MSVC (C4996, an error under /WX).
        char* buffer = nullptr;
        std::size_t size = 0;
        if (_dupenv_s(&buffer, &size, key.c_str()) != 0 || buffer == nullptr) {
            return std::nullopt;
        }
        std::string value(buffer);
        std::free(buffer);
        return value;
#else
        const char* value = std::getenv(key.c_str());  // NOLINT(concurrency-mt-unsafe)
        if (value == nullptr) {
            return std::nullopt;
        }
        return std::string(value);
#endif
    };
}

EnvLookup layered(EnvLookup primary, std::map<std::string, std::string> dotenv) {
    return [primary = std::move(primary),
            dotenv = std::move(dotenv)](std::string_view name) -> std::optional<std::string> {
        if (auto value = primary(name)) {
            return value;
        }
        if (const auto it = dotenv.find(std::string(name)); it != dotenv.end()) {
            return it->second;
        }
        return std::nullopt;
    };
}

Settings load_settings(const EnvLookup& env) {
    Settings s;
    s.gemini_api_key = non_empty(env, "GEMINI_API_KEY").value_or("");
    s.gemini_model =
        non_empty(env, "PODCLASS_GEMINI_MODEL").value_or(std::string(kDefaultGeminiModel));
    s.groq_api_key = non_empty(env, "GROQ_API_KEY").value_or("");
    s.groq_model = non_empty(env, "PODCLASS_GROQ_MODEL").value_or(std::string(kDefaultGroqModel));
    s.local_llm_url = non_empty(env, "PODCLASS_LOCAL_LLM_URL").value_or("");
    s.local_llm_model = non_empty(env, "PODCLASS_LOCAL_LLM_MODEL").value_or("local");
    s.stt_model_dir = non_empty(env, "PODCLASS_STT_MODEL_DIR").value_or("");
    s.tts_model_dir = non_empty(env, "PODCLASS_TTS_MODEL_DIR").value_or("");
    s.data_dir = non_empty(env, "PODCLASS_DATA_DIR").value_or("data");
    s.tts_lexicon = non_empty(env, "PODCLASS_TTS_LEXICON").value_or("");
    s.espeak_path = non_empty(env, "PODCLASS_ESPEAK_PATH").value_or("");
    s.https_proxy = non_empty(env, "HTTPS_PROXY");
    if (!s.https_proxy) {
        s.https_proxy = non_empty(env, "https_proxy");
    }
    s.ca_cert_file = non_empty(env, "PODCLASS_CA_CERT_FILE").value_or("");
    return s;
}

std::string Settings::describe() const {
    return "GEMINI_API_KEY=" + std::string(gemini_api_key.empty() ? "(not set)" : "(set)") +
           ", GROQ_API_KEY=" + std::string(groq_api_key.empty() ? "(not set)" : "(set)") +
           ", local LLM=" + (local_llm_url.empty() ? "(none)" : local_llm_url) +
           ", TTS model=" + (tts_model_dir.empty() ? "(none)" : tts_model_dir) +
           ", model=" + gemini_model + ", proxy=" + (https_proxy ? "(set)" : "(none)") +
           ", extra CA file=" + (ca_cert_file.empty() ? "(none)" : ca_cert_file);
}

}  // namespace podclass::config
