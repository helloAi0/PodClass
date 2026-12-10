#include "services/explanation_engine.hpp"

#include "services/language_check.hpp"

#include <utility>

#include "services/lesson_validator.hpp"
#include "util/text.hpp"

namespace podclass::services {
namespace {

bool one_of(std::string_view value, std::initializer_list<std::string_view> allowed) {
    for (const auto a : allowed) {
        if (value == a) {
            return true;
        }
    }
    return false;
}

}  // namespace

ExplanationEngine::ExplanationEngine(std::shared_ptr<providers::ILLMProvider> llm)
    : llm_(std::move(llm)) {}

Result<void> ExplanationEngine::validate_request(std::string_view notes,
                                                 const LessonOptions& options) {
    const auto trimmed = text::trim(notes);
    if (trimmed.empty()) {
        return Error{ErrorCode::InvalidArgument, "the notes are empty"};
    }
    if (const auto chars = count_characters(trimmed); chars > kMaxSourceCharacters) {
        return Error{ErrorCode::InvalidArgument,
                     "the notes are " + std::to_string(chars) + " characters; the limit is " +
                         std::to_string(kMaxSourceCharacters) +
                         " (longer material will use Long-Form Listening)"};
    }
    if (!one_of(options.language, {"en", "hi", "hinglish"})) {
        return Error{ErrorCode::InvalidArgument, "language must be en, hi or hinglish"};
    }
    if (!one_of(options.level, {"school", "undergraduate", "postgraduate"})) {
        return Error{ErrorCode::InvalidArgument,
                     "level must be school, undergraduate or postgraduate"};
    }
    return ok();
}

Result<GeneratedLesson> ExplanationEngine::generate(std::string_view notes,
                                                    const LessonOptions& options,
                                                    std::stop_token token) const {
    // --- 1. Cheap checks first: no quota is spent on bad input ---------------
    if (auto valid = validate_request(notes, options); !valid) {
        return valid.error();
    }
    const auto trimmed = text::trim(notes);

    // --- 2. First attempt -----------------------------------------------------
    providers::LlmRequest request;
    request.system_instruction = build_system_instruction(options);
    request.user_content = wrap_source_material(trimmed);
    request.response_schema = lesson_schema_for_llm();
    request.temperature = 0.4;
    request.max_output_tokens = 8192;

    GeneratedLesson out;
    auto response = llm_->complete(request, token);
    if (!response) {
        return std::move(response).error();
    }
    out.attempts = 1;
    out.model = response->model;
    out.input_tokens = response->input_tokens;
    out.output_tokens = response->output_tokens;

    auto lesson = parse_lesson(response->text);
    std::vector<std::string> language_problems;
    if (lesson) {
        language_problems = find_language_problems(*lesson, options.language);
        if (language_problems.empty()) {
            out.lesson = std::move(lesson).value();
            return out;
        }
    }

    // --- 3. One repair attempt with the list of problems -------------------------
    if (token.stop_requested()) {
        return Error{ErrorCode::Cancelled, "cancelled before the repair attempt"};
    }
    const auto parsed = nlohmann::json::parse(response->text, nullptr, false);
    std::vector<std::string> problems =
        !language_problems.empty()
            ? language_problems
            : (parsed.is_discarded() ? std::vector<std::string>{"the answer was not valid JSON"}
                                     : find_lesson_problems(parsed));
    request.user_content = build_repair_content(trimmed, response->text, problems);
    request.temperature = 0.2;  // less creativity while fixing

    auto repaired = llm_->complete(request, token);
    if (!repaired) {
        return std::move(repaired).error();
    }
    out.attempts = 2;
    out.input_tokens += repaired->input_tokens;
    out.output_tokens += repaired->output_tokens;

    lesson = parse_lesson(repaired->text);
    if (!lesson) {
        return Error{ErrorCode::ParseError,
                     "the model's lesson was still invalid after one repair attempt: " +
                         lesson.error().message};
    }
    if (const auto still = find_language_problems(*lesson, options.language); !still.empty()) {
        return Error{ErrorCode::ParseError,
                     "the model's lesson was not in the requested language after one repair attempt: " + still.front()};
    }
    out.lesson = std::move(lesson).value();
    return out;
}

}  // namespace podclass::services
