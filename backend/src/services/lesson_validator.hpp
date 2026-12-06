// lesson_validator.hpp - decides whether LLM output is a usable lesson.
//
// Two layers:
//   1. JSON Schema (schemas/lesson.schema.json): shape, enums, lengths, counts.
//   2. Teaching rules a schema can't express: no LaTeX or code in spoken_text,
//      the lesson starts with an introduction and contains a recap.
// The problems are returned as plain sentences, so they can be sent back to
// the LLM in a repair request.
#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "domain/lesson.hpp"
#include "domain/result.hpp"

namespace podclass::services {

// The full schema used for validation.
[[nodiscard]] const nlohmann::json& lesson_schema();

// The schema sent to the LLM: the same structure, minus keywords some providers'
// structured-output modes reject ($schema, additionalProperties, minLength,
// maxLength). Our own validator still enforces all of them.
[[nodiscard]] nlohmann::json lesson_schema_for_llm();

// All problems found (empty = valid). At most `max_problems` are reported.
[[nodiscard]] std::vector<std::string> find_lesson_problems(const nlohmann::json& lesson,
                                                            std::size_t max_problems = 10);

// Parses LLM text into a Lesson, or ParseError listing the problems.
[[nodiscard]] Result<Lesson> parse_lesson(std::string_view text);

}  // namespace podclass::services
