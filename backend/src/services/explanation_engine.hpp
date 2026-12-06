// explanation_engine.hpp - notes in, validated Lesson out (Module A).
//
//   notes ──► limits ──► prompt ──► LLM ──► parse + validate ──► Lesson
//                                     ▲                │ problems
//                                     └── one repair ◄─┘
#pragma once

#include <memory>
#include <stop_token>
#include <string>
#include <string_view>

#include "domain/lesson.hpp"
#include "domain/result.hpp"
#include "providers/llm_provider.hpp"
#include "services/lesson_prompt.hpp"

namespace podclass::services {

struct GeneratedLesson {
    Lesson lesson;
    int attempts = 0;  // 1, or 2 if the repair was needed
    std::string model;
    int input_tokens = 0;   // summed over attempts
    int output_tokens = 0;  // summed over attempts
};

class ExplanationEngine {
public:
    explicit ExplanationEngine(std::shared_ptr<providers::ILLMProvider> llm);

    // The cheap checks generate() starts with (empty, too long, bad language or
    // level). Callers that accept requests asynchronously run it first, so bad
    // input is refused at once instead of becoming a failed job later.
    [[nodiscard]] static Result<void> validate_request(std::string_view notes,
                                                       const LessonOptions& options);

    // Errors: InvalidArgument (empty/too long/bad options, no LLM call made),
    // ParseError (still invalid after the repair attempt), Cancelled, or any
    // provider error (passed through so the caller's fallback chain can react).
    [[nodiscard]] Result<GeneratedLesson> generate(std::string_view notes,
                                                   const LessonOptions& options,
                                                   std::stop_token token) const;

private:
    std::shared_ptr<providers::ILLMProvider> llm_;
};

}  // namespace podclass::services
