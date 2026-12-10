#include "providers/phonemizer.hpp"

#include <array>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>

#ifdef _WIN32
#include <process.h>
#define PODCLASS_POPEN _popen
#define PODCLASS_PCLOSE _pclose
#define PODCLASS_GETPID _getpid
#define PODCLASS_NULL_DEVICE "NUL"
#else
#include <unistd.h>
#define PODCLASS_POPEN popen
#define PODCLASS_PCLOSE pclose
#define PODCLASS_GETPID getpid
#define PODCLASS_NULL_DEVICE "/dev/null"
#endif

namespace podclass::providers {

std::vector<std::string> split_ipa_output(std::string_view raw) {
    std::vector<std::string> lines;
    std::string current;
    const auto flush = [&] {
        // collapse runs of spaces and trim
        std::string clean;
        bool pending_space = false;
        for (const char c : current) {
            if (c == ' ' || c == '\t' || c == '\r') {
                pending_space = !clean.empty();
            } else {
                if (pending_space) clean.push_back(' ');
                pending_space = false;
                clean.push_back(c);
            }
        }
        if (!clean.empty()) lines.push_back(std::move(clean));
        current.clear();
    };
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '\n') {
            flush();
        } else if (c == '_') {
            current.push_back(' ');
        } else if (c == '(' ) {
            // "(en)" / "(hi)" / "(en-us)": a language marker, two to eight letters or '-' then ')'
            std::size_t j = i + 1;
            while (j < raw.size() && j - i <= 9 && ((raw[j] >= 'a' && raw[j] <= 'z') || raw[j] == '-')) ++j;
            if (j < raw.size() && raw[j] == ')' && j - i >= 3) {
                i = j;
            } else {
                current.push_back(c);
            }
        } else {
            current.push_back(c);
        }
    }
    flush();
    return lines;
}

std::vector<std::int32_t> utf8_to_codepoints(std::string_view text) {
    std::vector<std::int32_t> out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        int length = 0;
        std::int32_t cp = 0;
        if (lead < 0x80) {
            length = 1;
            cp = lead;
        } else if (lead >= 0xC2 && lead <= 0xDF) {
            length = 2;
            cp = lead & 0x1F;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            length = 3;
            cp = lead & 0x0F;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            length = 4;
            cp = lead & 0x07;
        }
        bool ok = length > 0 && i + static_cast<std::size_t>(length) <= text.size();
        for (int k = 1; ok && k < length; ++k) {
            const auto next = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if ((next & 0xC0) != 0x80) {
                ok = false;
            } else {
                cp = (cp << 6) | (next & 0x3F);
            }
        }
        if (ok && ((length == 3 && cp < 0x800) || (length == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
                   (cp >= 0xD800 && cp <= 0xDFFF))) {
            ok = false;  // overlong or surrogate
        }
        if (!ok) {
            out.push_back(0xFFFD);
            ++i;
        } else {
            out.push_back(cp);
            i += static_cast<std::size_t>(length);
        }
    }
    return out;
}

namespace {

// A program name or path that cannot be misread by a shell: no quotes, no &|;<>^%$`, no control chars.
bool safe_executable(const std::string& exe) {
    if (exe.empty() || exe.size() > 260) return false;
    for (const char c : exe) {
        const auto u = static_cast<unsigned char>(c);
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '-' || c == '_' || c == '.' || c == '/' || c == '\\' || c == ':' || c == ' ' ||
                        c == '+' || u >= 0x80;
        if (!ok) return false;
    }
    return true;
}

std::string run_and_read(const std::string& command) {
    std::string out;
    FILE* pipe = PODCLASS_POPEN(command.c_str(), "r");
    if (pipe == nullptr) return out;
    std::array<char, 4096> buffer{};
    while (true) {
        const std::size_t n = std::fread(buffer.data(), 1, buffer.size(), pipe);
        if (n == 0) break;
        out.append(buffer.data(), n);
    }
    const int status = PODCLASS_PCLOSE(pipe);
    if (status != 0) out.clear();
    return out;
}

std::string wrap_for_shell(const std::string& command) {
#ifdef _WIN32
    return "\"" + command + "\"";  // cmd.exe /c strips one pair of outer quotes
#else
    return command;
#endif
}

class EspeakPhonemizer final : public IPhonemizer {
public:
    explicit EspeakPhonemizer(std::string executable) : executable_(std::move(executable)) {}

    Result<std::vector<std::string>> to_ipa(std::string_view language, std::string_view text,
                                            std::stop_token token) override {
        if (language != "hi") {
            return Error{ErrorCode::InvalidArgument, "no phonemiser for language '" + std::string(language) + "'"};
        }
        if (token.stop_requested()) return Error{ErrorCode::Cancelled, "speech generation was cancelled"};

        // The text goes through a file we create, never through the command line.
        std::string body;
        for (const char c : text) {
            if (c != '\0') body.push_back(c);
        }
        if (body.find_first_not_of(" \t\r\n") == std::string::npos) {
            return Error{ErrorCode::InvalidArgument, "there is no text to speak"};
        }
        const auto path = std::filesystem::temp_directory_path() /
                          ("podclass-phonemes-" + std::to_string(PODCLASS_GETPID()) + "-" +
                           std::to_string(counter_.fetch_add(1)) + ".txt");
        {
            std::ofstream file(path, std::ios::binary);
            file << body;
            if (!file) return Error{ErrorCode::ProviderUnavailable, "could not write a temporary file for espeak-ng"};
        }
        struct Remove {
            std::filesystem::path p;
            ~Remove() {
                std::error_code ignored;
                std::filesystem::remove(p, ignored);
            }
        } cleanup{path};
        if (path.string().find('"') != std::string::npos) {
            return Error{ErrorCode::ProviderUnavailable, "the temporary folder name contains a quote"};
        }

        const std::string command = wrap_for_shell("\"" + executable_ + "\" -v hi -q --ipa -f \"" + path.string() +
                                                   "\" 2>" PODCLASS_NULL_DEVICE);
        const std::string raw = run_and_read(command);
        if (token.stop_requested()) return Error{ErrorCode::Cancelled, "speech generation was cancelled"};
        auto sentences = split_ipa_output(raw);
        if (sentences.empty()) {
            return Error{ErrorCode::ProviderUnavailable, "espeak-ng produced no phonemes for this text"};
        }
        return sentences;
    }

private:
    std::string executable_;
    std::atomic<unsigned> counter_{0};
};

}  // namespace

Result<std::shared_ptr<IPhonemizer>> make_espeak_phonemizer(const std::string& executable) {
    if (!safe_executable(executable)) {
        return Error{ErrorCode::InvalidArgument,
                     "PODCLASS_ESPEAK_PATH may only contain letters, digits, spaces and - _ . / \\ : +"};
    }
    const std::string probe = wrap_for_shell("\"" + executable + "\" --version 2>" PODCLASS_NULL_DEVICE);
    const std::string answer = run_and_read(probe);
    if (answer.rfind("eSpeak NG", 0) != 0) {
        return Error{ErrorCode::ProviderUnavailable,
                     "espeak-ng was not found (needed for Hindi speech). Install it or set PODCLASS_ESPEAK_PATH."};
    }
    return std::shared_ptr<IPhonemizer>(new EspeakPhonemizer(executable));
}

}  // namespace podclass::providers
