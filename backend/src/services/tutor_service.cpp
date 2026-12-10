#include "services/tutor_service.hpp"

#include "domain/voice.hpp"
#include "services/language_check.hpp"

#include <algorithm>

#include "audio/wav_writer.hpp"

namespace podclass::services {
namespace {

Error out_of_sync(const Error& cause) {
    return Error{ErrorCode::Internal, "tutor session is out of sync with its lesson: " + cause.message};
}

}  // namespace

TutorService::TutorService(std::shared_ptr<storage::ILessonRepository> lessons,
                           std::shared_ptr<storage::ITutorRepository> tutor,
                           std::shared_ptr<storage::AudioStore> audio_store,
                           std::shared_ptr<providers::ILLMProvider> llm,
                           std::shared_ptr<providers::ITTSEngine> tts, TutorServiceOptions options)
    : lessons_(std::move(lessons)),
      tutor_(std::move(tutor)),
      audio_store_(std::move(audio_store)),
      llm_(std::move(llm)),
      tts_(std::move(tts)),
      options_(options),
      pool_(options.workers, options.max_queued) {}

TutorService::~TutorService() {
    pool_.shutdown();
}

std::string TutorService::job_key(const std::string& lesson_id, std::uint64_t job_id) {
    // The job id is part of the key: a cancelled answer may still be winding down when the
    // next question is asked, and the pool allows one job per key.
    return "answer:" + lesson_id + ":" + std::to_string(job_id);
}

// ---- Session loading ---------------------------------------------------------

// Brings the saved session up to date with what the lesson has produced so far, so the machine
// never needs a callback from the lesson worker (and a restart loses nothing).
Result<TutorSession> TutorService::load_synced(const std::string& lesson_id) {
    auto lesson = lessons_->get(lesson_id);
    if (!lesson) {
        return lesson.error();
    }
    auto stored = tutor_->load_session(lesson_id);
    if (!stored) {
        return stored.error();
    }
    TutorSession session = stored->value_or(TutorSession{});
    const TutorSession before = session;

    const auto feed = [&](const TutorEvent& event) -> std::optional<Error> {
        auto next = apply_event(session, event);
        if (!next) {
            return out_of_sync(next.error());
        }
        session = next->session;
        return std::nullopt;
    };

    if (session.state == TutorState::Idle) {
        if (auto e = feed(LessonRequested{})) {
            return *e;
        }
    }
    if (!session.generation_finished) {
        const int stored_segments = static_cast<int>(lesson->segments.size());
        for (int i = session.segments_ready; i < stored_segments; ++i) {
            if (auto e = feed(SegmentReady{i})) {
                return *e;
            }
        }
        using storage::LessonStatus;
        if (lesson->status == LessonStatus::Completed && session.segments_ready > 0) {
            if (auto e = feed(GenerationFinished{})) {
                return *e;
            }
        } else if (lesson->status == LessonStatus::Failed || lesson->status == LessonStatus::Cancelled ||
                   (lesson->status == LessonStatus::Completed && session.segments_ready == 0)) {
            // A lesson that stopped early (failed or cancelled): the student may still hear what exists.
            if (auto e = feed(GenerationFailed{})) {
                return *e;
            }
        }
    }
    if (!(session == before) || !stored->has_value()) {
        if (auto saved = tutor_->save_session(lesson_id, session); !saved) {
            return saved.error();
        }
    }
    return session;
}

Result<TutorView> TutorService::view_of(const std::string& lesson_id, const TutorSession& session,
                                        std::optional<Position> resume_at) {
    auto turns = tutor_->turns(lesson_id);
    if (!turns) {
        return turns.error();
    }
    return TutorView{session, std::move(*turns), resume_at};
}

Result<TutorView> TutorService::get(const std::string& lesson_id) {
    const std::lock_guard lock(mutex_);
    auto session = load_synced(lesson_id);
    if (!session) {
        return session.error();
    }
    return view_of(lesson_id, *session);
}

// ---- Events from the client ----------------------------------------------------

Result<TutorView> TutorService::dispatch(const std::string& lesson_id, const TutorEvent& event,
                                         AnswerStyle style) {
    const std::lock_guard lock(mutex_);
    auto session = load_synced(lesson_id);
    if (!session) {
        return session.error();
    }
    auto transition = apply_event(*session, event);
    if (!transition) {
        return transition.error();
    }
    TutorSession next = transition->session;
    std::optional<Position> resume_at;
    std::optional<Error> late_error;  // reported to the caller after the session is saved

    for (const auto& effect : transition->effects) {
        if (const auto* job = std::get_if<StartAnswerJob>(&effect)) {
            storage::StoredTurn turn;
            turn.job_id = job->job_id;
            turn.question = job->question;
            turn.style = std::string(to_string(style));
            turn.about_segment = job->about ? job->about->segment_index : -1;
            turn.about_offset_ms = job->about ? job->about->offset_ms : 0;
            if (auto added = tutor_->add_turn(lesson_id, turn); !added) {
                return added.error();
            }
            auto submitted = pool_.submit(
                job_key(lesson_id, job->job_id),
                [this, lesson_id, id = job->job_id, q = job->question, style, about = job->about](
                    std::stop_token token) { run_answer(lesson_id, id, q, style, about, token); });
            if (!submitted) {
                // Queue full or shutting down: the question is not lost silently; the student stays
                // interrupted and can try again.
                (void)tutor_->finish_turn(lesson_id, job->job_id,
                                          {storage::TurnStatus::Failed, "", "", "", 0, submitted.error().message});
                if (auto back = apply_event(next, AnswerFailed{job->job_id}); back) {
                    next = back->session;
                }
                late_error = submitted.error();
            }
        } else if (const auto* cancel = std::get_if<CancelAnswerJob>(&effect)) {
            pool_.cancel(job_key(lesson_id, cancel->job_id));
            (void)tutor_->finish_turn(lesson_id, cancel->job_id, {storage::TurnStatus::Cancelled, "", "", "", 0, ""});
        } else if (const auto* at = std::get_if<ResumeAt>(&effect)) {
            resume_at = at->position;
        }
    }
    if (auto saved = tutor_->save_session(lesson_id, next); !saved) {
        return saved.error();
    }
    if (late_error) {
        return *late_error;
    }
    return view_of(lesson_id, next, resume_at);
}

Result<TutorView> TutorService::segment_finished(const std::string& lesson_id, int index) {
    return dispatch(lesson_id, SegmentFinished{index});
}

Result<TutorView> TutorService::interrupt(const std::string& lesson_id, int segment_index, int offset_ms) {
    return dispatch(lesson_id, Interrupt{segment_index, offset_ms});
}

Result<TutorView> TutorService::ask(const std::string& lesson_id, const std::string& question,
                                    AnswerStyle style) {
    return dispatch(lesson_id, Ask{question}, style);
}

Result<TutorView> TutorService::resume(const std::string& lesson_id) {
    return dispatch(lesson_id, Resume{});
}

// ---- The answer job ------------------------------------------------------------

Result<TutorContext> TutorService::build_context(const std::string& lesson_id, std::uint64_t job_id,
                                                 std::optional<Position> about) {
    auto lesson = lessons_->get(lesson_id);
    if (!lesson) {
        return lesson.error();
    }
    TutorContext context;
    context.title = lesson->title;
    context.language = lesson->language;
    context.level = lesson->level;
    context.voice = lesson->voice;
    for (const auto& s : lesson->segments) {
        context.segments.push_back({s.index, s.kind, s.display_text, s.spoken_text});
    }
    if (about && !context.segments.empty()) {
        // Interrupted while buffering: the place can be one past the last segment made so far.
        context.focus = std::min(about->segment_index, static_cast<int>(context.segments.size()) - 1);
    }
    auto turns = tutor_->turns(lesson_id);
    if (!turns) {
        return turns.error();
    }
    std::vector<HistoryTurn> history;
    for (const auto& t : *turns) {
        if (t.job_id < job_id && t.status == storage::TurnStatus::Ready) {
            history.push_back({t.question, t.answer_display});
        }
    }
    const std::size_t keep = std::min(history.size(), options_.history_turns);
    context.history.assign(history.end() - static_cast<std::ptrdiff_t>(keep), history.end());
    return context;
}

void TutorService::finish_cancelled(const std::string& lesson_id, std::uint64_t job_id) {
    // The machine already left Answering when the cancel was requested (an interrupt), or the
    // service is shutting down (recover() repairs that at the next start).
    (void)tutor_->finish_turn(lesson_id, job_id, {storage::TurnStatus::Cancelled, "", "", "", 0, ""});
}

void TutorService::finish_failed(const std::string& lesson_id, std::uint64_t job_id, const Error& error) {
    if (error.code == ErrorCode::Cancelled) {
        finish_cancelled(lesson_id, job_id);
        return;
    }
    const std::lock_guard lock(mutex_);
    if (auto stored = tutor_->load_session(lesson_id); stored && stored->has_value()) {
        if (auto next = apply_event(**stored, AnswerFailed{job_id}); next) {
            (void)tutor_->save_session(lesson_id, next->session);
        }
    }
    (void)tutor_->finish_turn(lesson_id, job_id,
                              {storage::TurnStatus::Failed, "", "", "", 0, error.message});
}

void TutorService::run_answer(const std::string& lesson_id, std::uint64_t job_id, std::string question,
                              AnswerStyle style, std::optional<Position> about, std::stop_token token) {
    if (token.stop_requested()) {
        finish_cancelled(lesson_id, job_id);
        return;
    }
    auto context = build_context(lesson_id, job_id, about);
    if (!context) {
        finish_failed(lesson_id, job_id, context.error());
        return;
    }
    providers::LlmRequest request;
    request.system_instruction = build_answer_system_instruction(*context, style);
    request.user_content = build_answer_content(*context, question);
    request.response_schema = answer_schema_for_llm();
    request.temperature = 0.3;
    request.max_output_tokens = 1500;

    auto reply = llm_->complete(request, token);
    if (!reply) {
        finish_failed(lesson_id, job_id, reply.error());
        return;
    }
    auto answer = parse_answer(reply->text);
    if (!answer) {
        finish_failed(lesson_id, job_id, Error{ErrorCode::ParseError, "the tutor's answer was not usable"});
        return;
    }
    if (token.stop_requested()) {
        finish_cancelled(lesson_id, job_id);
        return;
    }

    storage::TurnOutcome outcome;
    outcome.status = storage::TurnStatus::Ready;
    outcome.answer_display = answer->display_text;
    outcome.answer_spoken = answer->spoken_text;
    // A spoken text in the wrong script (Hindi in Latin letters, English for a Hindi lesson) would be read
    // wrongly by the voice, so the answer is shown as text only.
    if (tts_ && spoken_text_fits_language(answer->spoken_text, context->language)) {
        providers::TtsRequest speech;
        speech.text = answer->spoken_text;
        speech.language = context->language;
        if (const auto* v = VoiceLibrary::resolve(context->voice, context->language)) {
            speech.speaker_id = v->speaker_id;
            speech.speed = v->default_speed;
        }
        auto clip = tts_->synthesize(speech, token);
        if (!clip && clip.error().code == ErrorCode::Cancelled) {
            finish_cancelled(lesson_id, job_id);
            return;
        }
        // Any other voice problem (no voice for this language, an engine error) degrades to a
        // text-only answer: a written answer is still worth showing.
        if (clip) {
            if (auto wav = audio::encode_wav_pcm16(*clip); wav) {
                if (auto put = audio_store_->put(*wav, ".wav"); put) {
                    outcome.audio_hash = put->hash;
                    outcome.duration_ms = static_cast<int>(clip->duration_seconds() * 1000.0);
                }
            }
        }
    }

    const std::lock_guard lock(mutex_);
    auto stored = tutor_->load_session(lesson_id);
    if (!stored || !stored->has_value()) {
        finish_cancelled(lesson_id, job_id);
        return;
    }
    auto next = apply_event(**stored, AnswerReady{job_id});
    const bool accepted = next && next->session.state == TutorState::AnswerPlaying &&
                          (*stored)->state == TutorState::Answering && (*stored)->active_answer_job == job_id;
    if (!accepted) {
        // Stale: the student interrupted (and maybe asked again) while this answer was being made.
        finish_cancelled(lesson_id, job_id);
        return;
    }
    if (auto saved = tutor_->save_session(lesson_id, next->session); !saved) {
        (void)tutor_->finish_turn(lesson_id, job_id,
                                  {storage::TurnStatus::Failed, "", "", "", 0, saved.error().message});
        return;
    }
    (void)tutor_->finish_turn(lesson_id, job_id, outcome);
}

// ---- Startup repair ------------------------------------------------------------

Result<int> TutorService::recover() {
    const std::lock_guard lock(mutex_);
    auto waiting = tutor_->lessons_in_state(TutorState::Answering);
    if (!waiting) {
        return waiting.error();
    }
    int repaired = 0;
    for (const auto& id : *waiting) {
        auto stored = tutor_->load_session(id);
        if (!stored || !stored->has_value()) {
            continue;
        }
        auto next = apply_event(**stored, AnswerFailed{(*stored)->active_answer_job});
        if (next && tutor_->save_session(id, next->session)) {
            ++repaired;
        }
    }
    if (auto failed = tutor_->fail_pending_turns(); !failed) {
        return failed.error();
    }
    return repaired;
}

}  // namespace podclass::services
