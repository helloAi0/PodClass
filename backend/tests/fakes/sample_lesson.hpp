// sample_lesson.hpp - a valid lesson as the LLM would return it (for service/API tests).
#pragma once

#include <nlohmann/json.hpp>
#include <string>

namespace podclass::testing {

// A valid lesson in the requested language: English, Hindi (Devanagari) or Hinglish (read in Latin
// letters, spoken from Devanagari, see language_check.hpp).
inline std::string valid_lesson_json(const std::string& language = "en") {
    const bool hindi = language != "en";
    const bool roman_display = language == "hinglish";
    nlohmann::json segments = nlohmann::json::array();
    segments.push_back(
        {{"kind", "introduction"},
         {"display_text", roman_display ? "Ohm ka niyam: voltage, current aur resistance ka sambandh"
                          : hindi      ? "ओम का नियम: वोल्टेज, धारा और प्रतिरोध का संबंध"
                                       : "Ohm's law"},
         {"spoken_text", hindi ? "आज हम देखेंगे कि वोल्टेज, current और प्रतिरोध आपस में कैसे जुड़े हैं।"
                               : "Let's see how voltage, current and resistance connect."}});
    segments.push_back({{"kind", "equation_walkthrough"},
                        {"display_text", "$$V = I R$$"},
                        {"spoken_text", hindi ? "वोल्टेज धारा और प्रतिरोध के गुणनफल के बराबर होता है।"
                                              : "Voltage equals current times resistance."}});
    segments.push_back({{"kind", "recap"},
                        {"display_text", "Recap"},
                        {"spoken_text", hindi ? "तो प्रतिरोध बढ़ने पर धारा कम हो जाती है।"
                                              : "So, more resistance means less current."}});
    return nlohmann::json{{"title", "Ohm's law"},
                          {"language", language},
                          {"level", "school"},
                          {"segments", segments}}
        .dump();
}

}  // namespace podclass::testing
