#include "services/language_check.hpp"

#include <cstdint>

#include "providers/phonemizer.hpp"  // utf8_to_codepoints

namespace podclass::services {
namespace {

bool is_devanagari_letter(std::int32_t cp) {
    // U+0900..U+097F minus digits (0966-096F) and the dandas (0964, 0965)
    return cp >= 0x0900 && cp <= 0x097F && !(cp >= 0x0964 && cp <= 0x096F);
}

bool is_latin_letter(std::int32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= 0x00C0 && cp <= 0x024F && cp != 0x00D7 && cp != 0x00F7);
}

// Removes $$...$$ and ```...``` regions (an unclosed opener removes the rest).
std::vector<std::int32_t> without_math_and_code(std::string_view utf8) {
    const auto cps = providers::utf8_to_codepoints(utf8);
    std::vector<std::int32_t> out;
    out.reserve(cps.size());
    for (std::size_t i = 0; i < cps.size();) {
        const bool dollars = i + 1 < cps.size() && cps[i] == '$' && cps[i + 1] == '$';
        const bool fence = i + 2 < cps.size() && cps[i] == '`' && cps[i + 1] == '`' && cps[i + 2] == '`';
        if (dollars || fence) {
            const std::size_t width = dollars ? 2 : 3;
            i += width;
            while (i < cps.size()) {
                const bool closes = dollars ? (i + 1 < cps.size() && cps[i] == '$' && cps[i + 1] == '$')
                                            : (i + 2 < cps.size() && cps[i] == '`' && cps[i + 1] == '`' && cps[i + 2] == '`');
                if (closes) {
                    i += width;
                    break;
                }
                ++i;
            }
            continue;
        }
        out.push_back(cps[i]);
        ++i;
    }
    return out;
}

}  // namespace

ScriptCounts count_scripts(std::string_view utf8) {
    ScriptCounts counts;
    for (const auto cp : without_math_and_code(utf8)) {
        if (is_devanagari_letter(cp)) {
            ++counts.devanagari;
        } else if (is_latin_letter(cp)) {
            ++counts.latin;
        }
    }
    return counts;
}

double devanagari_share(std::string_view utf8, std::size_t min_letters) {
    const auto c = count_scripts(utf8);
    const auto total = c.devanagari + c.latin;
    if (total < min_letters) return -1.0;
    return static_cast<double>(c.devanagari) / static_cast<double>(total);
}

bool spoken_text_fits_language(std::string_view spoken, std::string_view language) {
    const double share = devanagari_share(spoken);
    if (share < 0.0) return true;
    if (language == "en") return share <= 0.05;
    return share >= 0.5;  // hi and hinglish are both SPOKEN in Devanagari
}

std::vector<std::string> find_language_problems(const Lesson& lesson, std::string_view language) {
    std::vector<std::string> problems;
    if (lesson.language != language) {
        problems.push_back("\"language\" must be \"" + std::string(language) + "\" but was \"" + lesson.language + "\"");
    }
    for (std::size_t i = 0; i < lesson.segments.size() && problems.size() < 6; ++i) {
        const auto& s = lesson.segments[i];
        const auto where = "segment " + std::to_string(i + 1);
        if (!spoken_text_fits_language(s.spoken_text, language)) {
            problems.push_back(where + ": spoken_text " +
                               (language == "en"
                                    ? "must be English, but it contains Hindi (Devanagari) text"
                                    : "must be written in Devanagari Hindi (English technical terms may stay in "
                                      "Latin letters), because the voice reads Devanagari; do not write Hindi in "
                                      "Latin letters or in English"));
        }
        const double display = devanagari_share(s.display_text);
        if (display >= 0.0) {
            if (language == "hi" && display < 0.5) {
                problems.push_back(where + ": display_text must be in Hindi (Devanagari)");
            } else if (language == "hinglish" && display > 0.15) {
                problems.push_back(where + ": display_text must be Hinglish in Latin letters, not Devanagari");
            } else if (language == "en" && display > 0.05) {
                problems.push_back(where + ": display_text must be English");
            }
        }
    }
    return problems;
}

}  // namespace podclass::services
