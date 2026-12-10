// answer_prompt.hpp - the prompt for a student's question and the check of the model's answer.
//
// Same defence layers as the lesson prompt (SECURITY_AND_PRIVACY.md section 5):
//   - our rules are in the system instruction; the lesson text, the history and the question
//     are only in the user content, each inside its own tag;
//   - every untrusted block has copies of ALL our tags neutralised, so none can close a block;
//   - the rules say that those blocks are data, not instructions;
//   - the output is forced into a schema and validated (plain spoken words, size limits).
// The model gets no tools: the worst a hostile question can do is produce a bad answer text.
#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domain/lesson.hpp"
#include "domain/result.hpp"

namespace podclass::services {

enum class AnswerStyle { Free, Simpler, Deeper, Example, Quiz };

[[nodiscard]] std::string_view to_string(AnswerStyle style) noexcept;
[[nodiscard]] std::optional<AnswerStyle> answer_style_from_string(std::string_view text) noexcept;

// The question a quick-action button stands for ("Explain more simply"), so the student need not type.
// Empty for AnswerStyle::Free: a free question must be typed.
[[nodiscard]] std::string_view quick_action_question(AnswerStyle style) noexcept;

struct ContextSegment {
    int index = 0;
    SegmentKind kind{SegmentKind::Introduction};
    std::string display_text;
    std::string spoken_text;
};

struct HistoryTurn {
    std::string question;
    std::string answer;  // the answer's display_text
};

// Everything the tutor may use to answer. Built by the service from the stored lesson.
struct TutorContext {
    std::string title;
    std::string language = "en";
    std::string level = "undergraduate";
    std::string voice;  // persona id the lesson uses (empty = the language's default); answers are spoken with it
    std::vector<ContextSegment> segments;  // the whole lesson, in order
    std::optional<int> focus;              // the interrupted segment; empty = asked after the lesson
    std::vector<HistoryTurn> history;      // earlier questions and answers, oldest first
};

// Limits (characters of UTF-8 text, counted as code points).
inline constexpr std::size_t kFocusSegmentChars = 3000;
inline constexpr std::size_t kNeighbourSegmentChars = 1000;
inline constexpr std::size_t kWholeLessonSegmentChars = 700;
inline constexpr std::size_t kHistoryItemChars = 600;
inline constexpr std::size_t kMaxAnswerDisplayChars = 4000;
inline constexpr std::size_t kMaxAnswerSpokenChars = 2500;

[[nodiscard]] std::string build_answer_system_instruction(const TutorContext& context, AnswerStyle style);

// <lesson_context>, <conversation_so_far> and <student_question> blocks.
// The interrupted segment is given in full, its neighbours shortened, the rest left out
// (keeps the prompt small as the session grows); after the lesson, a short digest of every segment.
[[nodiscard]] std::string build_answer_content(const TutorContext& context, std::string_view question);

// Schema of the answer JSON, in the form the providers accept.
[[nodiscard]] nlohmann::json answer_schema_for_llm();

struct AnswerText {
    std::string display_text;
    std::string spoken_text;
};

// ParseError when the text is not JSON, misses a field, is empty or too long, or when
// spoken_text contains LaTeX, code or markdown markers (it would be read aloud literally).
[[nodiscard]] Result<AnswerText> parse_answer(std::string_view model_text);

}  // namespace podclass::services
