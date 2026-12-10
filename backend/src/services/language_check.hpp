// language_check.hpp - is the text really in the language the student asked for?
//
// A model asked for Hindi sometimes answers in English (or the reverse), and a Hindi voice reading
// Roman letters sounds wrong (espeak-ng reads "hai" as the English word, measured in ADR 0007's
// follow-up). The check looks only at the SCRIPT of the letters, never at meaning, so it is cheap,
// deterministic and testable:
//   en        spoken and display text: (almost) no Devanagari
//   hi        spoken text mostly Devanagari; display text mostly Devanagari
//   hinglish  display text in Latin letters (that is what Hinglish is); spoken text in Devanagari,
//             because the Hindi voice reads Devanagari correctly and misreads Roman Hindi
// English technical terms inside Hindi text are allowed (the share is a threshold, not "all").
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "domain/lesson.hpp"

namespace podclass::services {

struct ScriptCounts {
    std::size_t devanagari = 0;  // letters and vowel signs, not digits or the danda "।"
    std::size_t latin = 0;       // A-Z, a-z and accented Latin letters
};

// Counts letters by script. Text inside $$...$$ (equations) and ``` fences (code) is skipped.
[[nodiscard]] ScriptCounts count_scripts(std::string_view utf8);

// devanagari / (devanagari + latin), or -1 when the text has fewer than `min_letters` such letters
// (too little to judge: equations, numbers, one-word titles).
[[nodiscard]] double devanagari_share(std::string_view utf8, std::size_t min_letters = 12);

// True when spoken text suits `language` ("en" | "hi" | "hinglish"); too-short text passes.
[[nodiscard]] bool spoken_text_fits_language(std::string_view spoken, std::string_view language);

// Sentences describing what is wrong, for a repair request to the model. Empty = fine.
// Also checks that the lesson says the language that was asked for.
[[nodiscard]] std::vector<std::string> find_language_problems(const Lesson& lesson, std::string_view language);

}  // namespace podclass::services
