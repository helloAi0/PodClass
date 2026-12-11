// podcast_validator.hpp - decides whether LLM output (or the student's edited script) is a usable episode script.
//
// Rules a schema cannot express live here, and every problem is a plain sentence so it can be sent back to the model
// in a repair request or shown next to the editor:
//   * shape: title, language, turns of {speaker, text}; speakers are roles of this episode;
//   * the presenter opens and closes; every host speaks at least twice; nobody speaks twice in a row;
//   * spoken text only: no LaTeX, markdown, code, links or stage directions such as "(laughs)";
//   * "no filler": no turn repeated word for word, no turn shorter than 3 words except short reactions by the student;
//   * the script is in the language that was asked for (script-of-letters check, language_check.hpp);
//   * size limits, so one request cannot ask the speech engine for hours of audio.
#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "domain/podcast.hpp"

namespace podclass::services {

struct PodcastLimits {
    std::size_t min_turns = 6;
    std::size_t max_turns = 120;
    std::size_t max_turn_chars = 900;    // bytes of UTF-8
    std::size_t max_title_chars = 120;
    std::size_t max_total_words = 4500;  // about 30 minutes of speech
};

// The JSON the model is asked for (structured-output friendly: no minLength/maxLength).
[[nodiscard]] nlohmann::json podcast_schema_for_llm(int host_count);

// All problems found (empty = valid), at most `max_problems`. `host_count` is 2 or 3.
[[nodiscard]] std::vector<std::string> find_script_problems(const PodcastScript& script, int host_count,
                                                            const PodcastLimits& limits = {}, std::size_t max_problems = 10);

// JSON -> script. ParseError when the JSON is not shaped like a script at all (wrong types, unknown speaker).
[[nodiscard]] Result<PodcastScript> script_from_json(const nlohmann::json& value);
[[nodiscard]] nlohmann::json script_to_json(const PodcastScript& script);

// Text from the model -> a valid script, or ParseError listing the problems.
[[nodiscard]] Result<PodcastScript> parse_script(std::string_view text, int host_count, std::string_view language,
                                                 const PodcastLimits& limits = {});

}  // namespace podclass::services
