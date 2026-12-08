// tutor_repository.hpp - where tutor sessions and question/answer turns live.
// Separate from ILessonRepository (a lesson does not need to know about tutoring), but
// implemented by the same SQLite class so both share one connection and one lock.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domain/result.hpp"
#include "domain/tutor_state.hpp"

namespace podclass::storage {

enum class TurnStatus { Pending, Ready, Failed, Cancelled };

[[nodiscard]] std::string_view to_string(TurnStatus status) noexcept;

// One question and its answer. `job_id` is the machine's answer-job id (1, 2, 3 ... per lesson).
struct StoredTurn {
    std::uint64_t job_id = 0;
    std::string question;
    std::string style;           // "free" | "simpler" | "deeper" | "example" | "quiz"
    int about_segment = -1;      // -1: asked after the lesson
    int about_offset_ms = 0;
    TurnStatus status{TurnStatus::Pending};
    std::string answer_display;  // what is shown (may hold LaTeX)
    std::string answer_spoken;   // what is voiced (plain words)
    std::string audio_hash;      // empty when there is no voice
    int duration_ms = 0;
    std::string error_message;   // when Failed
    std::int64_t created_at = 0;
};

// What finish_turn records.
struct TurnOutcome {
    TurnStatus status{TurnStatus::Ready};
    std::string answer_display;
    std::string answer_spoken;
    std::string audio_hash;
    int duration_ms = 0;
    std::string error_message;
};

class ITutorRepository {
public:
    virtual ~ITutorRepository() = default;

    // nullopt when the lesson has no session yet. A stored session that breaks the machine's
    // invariants is reported as Internal (a corrupt row must not be trusted).
    virtual Result<std::optional<TutorSession>> load_session(const std::string& lesson_id) = 0;
    // Insert or replace. NotFound if the lesson does not exist.
    virtual Result<void> save_session(const std::string& lesson_id, const TutorSession& session) = 0;
    // Lessons whose stored session is in `state` (used by crash recovery).
    virtual Result<std::vector<std::string>> lessons_in_state(TutorState state) = 0;

    // Conflict if (lesson, job_id) exists; NotFound if the lesson does not.
    virtual Result<void> add_turn(const std::string& lesson_id, const StoredTurn& turn) = 0;
    // Moves Pending -> Ready/Failed/Cancelled exactly once; Conflict if already finished
    // (so a late result cannot overwrite a cancellation), NotFound if the turn is unknown.
    virtual Result<void> finish_turn(const std::string& lesson_id, std::uint64_t job_id,
                                     const TurnOutcome& outcome) = 0;
    // Oldest first.
    virtual Result<std::vector<StoredTurn>> turns(const std::string& lesson_id) = 0;
    // After a crash, Pending turns will never finish: mark them Failed("interrupted").
    virtual Result<int> fail_pending_turns() = 0;

protected:
    ITutorRepository() = default;
    ITutorRepository(const ITutorRepository&) = default;
    ITutorRepository& operator=(const ITutorRepository&) = default;
};

}  // namespace podclass::storage
