// sample_lesson.hpp - a valid lesson as the LLM would return it (for service/API tests).
#pragma once

#include <nlohmann/json.hpp>
#include <string>

namespace podclass::testing {

inline std::string valid_lesson_json(const std::string& language = "en") {
    nlohmann::json segments = nlohmann::json::array();
    segments.push_back({{"kind", "introduction"},
                        {"display_text", "Ohm's law"},
                        {"spoken_text", "Let's see how voltage, current and resistance connect."}});
    segments.push_back({{"kind", "equation_walkthrough"},
                        {"display_text", "$$V = I R$$"},
                        {"spoken_text", "Voltage equals current times resistance."}});
    segments.push_back({{"kind", "recap"},
                        {"display_text", "Recap"},
                        {"spoken_text", "So, more resistance means less current."}});
    return nlohmann::json{{"title", "Ohm's law"},
                          {"language", language},
                          {"level", "school"},
                          {"segments", segments}}
        .dump();
}

}  // namespace podclass::testing
