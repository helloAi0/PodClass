// tutor_state.hpp - the tutor state machine (ARCHITECTURE.md section 6) as a PURE function.
//
//   apply_event(session, event)  ->  Result<Transition{ new session, effects }>
//
// No threads, no database, no clock, no network. The caller (a service, in a later task)
// performs the returned *effects* (start an answer job, cancel one, ...) and persists the
// new session. Because nothing here has side effects, every transition can be tested
// exhaustively and replayed from a saved session after a restart or a page refresh.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "domain/result.hpp"

namespace podclass {

enum class TutorState {
    Idle,           // nothing requested yet
    Generating,     // lesson is being made, nothing playable yet
    Playing,        // a lesson segment is playing
    Buffering,      // the next segment is not made yet
    Interrupted,    // the student pressed Interrupt; waiting for a question or Resume
    Answering,      // an answer job is running
    AnswerPlaying,  // the answer is ready and playing
    Completed,      // the whole lesson was played
    Failed          // the lesson could not be made (or stopped early)
};

[[nodiscard]] std::string_view to_string(TutorState state) noexcept;
[[nodiscard]] std::optional<TutorState> tutor_state_from_string(std::string_view name) noexcept;

// A place in the lesson: which segment and how far into it.
struct Position {
    int segment_index{0};
    int offset_ms{0};
    friend bool operator==(const Position&, const Position&) = default;
};

// Everything the machine remembers. Small and copyable, so it can be saved as-is.
struct TutorSession {
    TutorState state{TutorState::Idle};
    int segments_ready{0};            // segments 0..segments_ready-1 exist
    bool generation_finished{false};  // no more segments will arrive
    bool generation_failed{false};    // ...because generation failed
    int current_segment{0};           // playing (Playing) or next to play (Buffering)
    std::optional<Position> resume_point;  // where Resume continues; set while interrupted/answering
    bool after_lesson{false};         // the question was asked after the lesson ended: Resume -> Completed
    std::uint64_t answer_jobs_started{0};  // ids of answer jobs are 1, 2, 3, ...
    std::uint64_t active_answer_job{0};    // 0 = none; non-zero only in Answering

    friend bool operator==(const TutorSession&, const TutorSession&) = default;
};

// ---- Events (inputs) -------------------------------------------------------
struct LessonRequested {};
struct SegmentReady { int index; };        // from the server, in order 0, 1, 2, ...
struct GenerationFinished {};              // from the server: every segment exists
struct GenerationFailed {};                // from the server
struct SegmentFinished { int index; };     // from the client: segment `index` played to the end
struct Interrupt { int segment_index; int offset_ms; };  // from the client
struct Ask { std::string question; };      // from the client
struct AnswerReady { std::uint64_t job_id; };   // from the answer job
struct AnswerFailed { std::uint64_t job_id; };  // from the answer job
struct Resume {};                          // from the client
struct Retry {};                           // from the client, after Failed

using TutorEvent = std::variant<LessonRequested, SegmentReady, GenerationFinished, GenerationFailed,
                                SegmentFinished, Interrupt, Ask, AnswerReady, AnswerFailed, Resume, Retry>;

[[nodiscard]] std::string_view event_name(const TutorEvent& event) noexcept;

// ---- Effects (outputs): what the caller must now do ------------------------
struct StartGeneration {};
struct StartAnswerJob {
    std::uint64_t job_id;
    std::string question;
    std::optional<Position> about;  // the interrupted place; empty for a question after the lesson
};
struct CancelAnswerJob { std::uint64_t job_id; };
struct ResumeAt { Position position; };  // tell the client where to continue

using TutorEffect = std::variant<StartGeneration, StartAnswerJob, CancelAnswerJob, ResumeAt>;

struct Transition {
    TutorSession session;
    std::vector<TutorEffect> effects;
};

inline constexpr std::size_t kMaxQuestionBytes = 2000;

// Applies one event. Errors: Conflict (the event is not allowed in this state; the session is
// unchanged), InvalidArgument (bad index, offset or question). Stale answer events are NOT errors:
// they succeed and change nothing, because "the answer arrived just after I interrupted" is normal.
[[nodiscard]] Result<Transition> apply_event(const TutorSession& session, const TutorEvent& event);

// True if the session obeys the invariants listed in tutor_state.cpp. Used by tests and by the
// future loader to reject a corrupt saved session.
[[nodiscard]] bool is_consistent(const TutorSession& session) noexcept;

}  // namespace podclass
