// tutor_service.hpp - Module B: interrupt, ask, answer, resume (ARCHITECTURE.md 5.2 and 6).
//
// The state machine (domain/tutor_state) decides WHAT may happen; this class makes it happen:
//
//   request ─► lock ─► load session ─► sync with the lesson ─► apply_event ─► save ─► run effects
//                                         (new segments, finished?)             │
//                         StartAnswerJob ─► turn row (pending) ─► JobPool ─► [worker]
//                              prompt ─► LLM ─► validate ─► voice ─► store ─► AnswerReady ─► turn ready
//
// One mutex serialises load-apply-save per service (simple and correct; the work inside is tiny,
// the slow LLM/voice calls run outside it). The saved session is the only truth, so a restart or a
// page refresh restores the same state; recover() repairs sessions that were waiting for an answer.
#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "domain/result.hpp"
#include "domain/tutor_state.hpp"
#include "jobs/job_pool.hpp"
#include "providers/llm_provider.hpp"
#include "providers/tts_engine.hpp"
#include "services/answer_prompt.hpp"
#include "storage/audio_store.hpp"
#include "storage/lesson_repository.hpp"
#include "storage/tutor_repository.hpp"

namespace podclass::services {

struct TutorServiceOptions {
    std::size_t workers = 2;       // answers made at once
    std::size_t max_queued = 8;    // waiting answers before "busy"
    std::size_t history_turns = 3; // earlier Q&A pairs given to the model
};

// What a caller (the HTTP layer, later) needs to show.
struct TutorView {
    TutorSession session;
    std::vector<storage::StoredTurn> turns;  // oldest first
    std::optional<Position> resume_at;       // filled only by resume()
};

class TutorService {
public:
    // `tts` may be null: answers are then text only.
    TutorService(std::shared_ptr<storage::ILessonRepository> lessons,
                 std::shared_ptr<storage::ITutorRepository> tutor,
                 std::shared_ptr<storage::AudioStore> audio_store,
                 std::shared_ptr<providers::ILLMProvider> llm,
                 std::shared_ptr<providers::ITTSEngine> tts, TutorServiceOptions options = {});
    ~TutorService();

    TutorService(const TutorService&) = delete;
    TutorService& operator=(const TutorService&) = delete;

    // Current state (after syncing with the lesson's progress). NotFound: no such lesson.
    [[nodiscard]] Result<TutorView> get(const std::string& lesson_id);

    // The client finished playing segment `index`.
    [[nodiscard]] Result<TutorView> segment_finished(const std::string& lesson_id, int index);

    // The student pressed Interrupt at (segment, offset). Cancels a running answer.
    [[nodiscard]] Result<TutorView> interrupt(const std::string& lesson_id, int segment_index, int offset_ms);

    // Asks a question (after an interrupt, or after the lesson). RateLimited when the answer
    // queue is full: the session then stays interrupted.
    [[nodiscard]] Result<TutorView> ask(const std::string& lesson_id, const std::string& question,
                                        AnswerStyle style = AnswerStyle::Free);

    // Continue the lesson. `resume_at` in the result is the stored place, never a guess.
    [[nodiscard]] Result<TutorView> resume(const std::string& lesson_id);

    // Call once at startup: a session left "answering" by a crash becomes "interrupted" and its
    // pending turn "failed". Returns how many sessions were repaired.
    [[nodiscard]] Result<int> recover();

    void shutdown() { pool_.shutdown(); }

private:
    Result<TutorSession> load_synced(const std::string& lesson_id);  // caller holds mutex_
    Result<TutorView> view_of(const std::string& lesson_id, const TutorSession& session,
                              std::optional<Position> resume_at = std::nullopt);
    Result<TutorView> dispatch(const std::string& lesson_id, const TutorEvent& event,
                               AnswerStyle style = AnswerStyle::Free);
    void run_answer(const std::string& lesson_id, std::uint64_t job_id, std::string question,
                    AnswerStyle style, std::optional<Position> about, std::stop_token token);
    void finish_failed(const std::string& lesson_id, std::uint64_t job_id, const Error& error);
    void finish_cancelled(const std::string& lesson_id, std::uint64_t job_id);
    Result<TutorContext> build_context(const std::string& lesson_id, std::uint64_t job_id,
                                       std::optional<Position> about);
    static std::string job_key(const std::string& lesson_id, std::uint64_t job_id);

    std::shared_ptr<storage::ILessonRepository> lessons_;
    std::shared_ptr<storage::ITutorRepository> tutor_;
    std::shared_ptr<storage::AudioStore> audio_store_;
    std::shared_ptr<providers::ILLMProvider> llm_;
    std::shared_ptr<providers::ITTSEngine> tts_;
    TutorServiceOptions options_;
    std::mutex mutex_;   // load-apply-save of one session at a time
    jobs::JobPool pool_; // declared last: destroyed (and joined) first
};

}  // namespace podclass::services
