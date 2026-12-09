#include "domain/tutor_state.hpp"

#include <array>
#include <utility>

#include "util/text.hpp"

namespace podclass {
namespace {

struct StateName {
    TutorState state;
    std::string_view name;
};
constexpr std::array<StateName, 9> kNames{{
    {TutorState::Idle, "idle"},
    {TutorState::Generating, "generating"},
    {TutorState::Playing, "playing"},
    {TutorState::Buffering, "buffering"},
    {TutorState::Interrupted, "interrupted"},
    {TutorState::Answering, "answering"},
    {TutorState::AnswerPlaying, "answer_playing"},
    {TutorState::Completed, "completed"},
    {TutorState::Failed, "failed"},
}};

Error conflict(const TutorSession& s, const TutorEvent& e) {
    return Error{ErrorCode::Conflict, std::string("cannot ") + std::string(event_name(e)) + " while " +
                                          std::string(to_string(s.state))};
}
Error invalid(std::string message) { return Error{ErrorCode::InvalidArgument, std::move(message)}; }

Transition same(const TutorSession& s) { return Transition{s, {}}; }

bool lesson_is_live(TutorState st) {
    return st == TutorState::Generating || st == TutorState::Playing || st == TutorState::Buffering ||
           st == TutorState::Interrupted || st == TutorState::Answering || st == TutorState::AnswerPlaying;
}

// The state to enter when playback should (re)start at s.current_segment.
TutorState playing_or_buffering(const TutorSession& s) {
    return s.current_segment < s.segments_ready ? TutorState::Playing : TutorState::Buffering;
}

// What happens when there is nothing more to play after the last ready segment.
TutorState end_of_lesson_state(const TutorSession& s) {
    return s.generation_failed ? TutorState::Failed : TutorState::Completed;
}

Result<Transition> on_segment_ready(TutorSession s, const SegmentReady& e, const TutorEvent& ev) {
    if (!lesson_is_live(s.state) || s.generation_finished) return conflict(s, ev);
    if (e.index < 0) return invalid("segment index must not be negative");
    if (e.index < s.segments_ready) return same(s);  // duplicate delivery: harmless
    if (e.index > s.segments_ready) return invalid("segments must arrive in order");
    ++s.segments_ready;
    if (s.state == TutorState::Generating) {
        s.state = TutorState::Playing;  // first segment ready (index 0)
        s.current_segment = 0;
    } else if (s.state == TutorState::Buffering) {
        s.state = TutorState::Playing;  // the awaited segment arrived
    }
    return Transition{s, {}};
}

Result<Transition> on_generation_finished(TutorSession s, const TutorEvent& ev) {
    if (!lesson_is_live(s.state) || s.generation_finished) return conflict(s, ev);
    if (s.segments_ready == 0) return Error{ErrorCode::Conflict, "a lesson with no segments cannot finish"};
    s.generation_finished = true;
    if (s.state == TutorState::Buffering) s.state = end_of_lesson_state(s);  // nothing more will come
    return Transition{s, {}};
}

Result<Transition> on_generation_failed(TutorSession s, const TutorEvent& ev) {
    if (!lesson_is_live(s.state) || s.generation_finished) return conflict(s, ev);
    s.generation_finished = true;
    s.generation_failed = true;
    if (s.state == TutorState::Generating || s.state == TutorState::Buffering) {
        s.state = TutorState::Failed;
        s.resume_point.reset();
    }
    // Otherwise the student keeps what already exists; the end of the lesson becomes Failed.
    return Transition{s, {}};
}

Result<Transition> on_segment_finished(TutorSession s, const SegmentFinished& e, const TutorEvent& ev) {
    if (s.state != TutorState::Playing) return conflict(s, ev);
    // The client is the only one who sees playback (Next, Previous, "play from here" and seeking all
    // move it), so it says which segment it finished; we only check that the segment exists.
    if (e.index < 0 || e.index >= s.segments_ready) return invalid("no such segment");
    s.current_segment = e.index + 1;
    if (s.current_segment < s.segments_ready) {
        // stays Playing, now on the next segment
    } else if (s.generation_finished) {
        s.state = end_of_lesson_state(s);
    } else {
        s.state = TutorState::Buffering;
    }
    return Transition{s, {}};
}

Result<Transition> on_interrupt(TutorSession s, const Interrupt& e, const TutorEvent& ev) {
    switch (s.state) {
        case TutorState::Playing: {
            // The client reports where it is (see on_segment_finished); the segment must exist.
            if (e.segment_index < 0 || e.segment_index >= s.segments_ready) return invalid("no such segment");
            if (e.offset_ms < 0) return invalid("offset must not be negative");
            s.current_segment = e.segment_index;
            s.resume_point = Position{e.segment_index, e.offset_ms};
            s.state = TutorState::Interrupted;
            return Transition{s, {}};
        }
        case TutorState::Buffering: {
            // Usually the client is waiting for the next segment (index == segments_ready, nothing
            // playing): Resume continues at its start. If the student went back to an earlier part
            // meanwhile, the reported place is that part.
            if (e.segment_index < 0 || e.segment_index > s.segments_ready) return invalid("no such segment");
            if (e.offset_ms < 0) return invalid("offset must not be negative");
            const bool waiting_for_next = e.segment_index == s.segments_ready;
            s.current_segment = e.segment_index;
            s.resume_point = Position{e.segment_index, waiting_for_next ? 0 : e.offset_ms};
            s.state = TutorState::Interrupted;
            return Transition{s, {}};
        }
        case TutorState::Answering: {
            // A second interrupt: the first answer is no longer wanted.
            Transition t{s, {CancelAnswerJob{s.active_answer_job}}};
            t.session.active_answer_job = 0;
            t.session.state = TutorState::Interrupted;
            return t;
        }
        case TutorState::AnswerPlaying:
            s.state = TutorState::Interrupted;  // a follow-up question is coming
            return Transition{s, {}};
        case TutorState::Interrupted:
            return same(s);  // a double tap is not an error and changes nothing
        default:
            return conflict(s, ev);
    }
}

Result<Transition> on_ask(TutorSession s, const Ask& e, const TutorEvent& ev) {
    if (s.state != TutorState::Interrupted && s.state != TutorState::Completed) return conflict(s, ev);
    const std::string question{text::trim(e.question)};
    if (question.empty()) return invalid("the question is empty");
    if (question.size() > kMaxQuestionBytes) return invalid("the question is too long");
    if (s.state == TutorState::Completed) {
        s.after_lesson = true;
        s.resume_point.reset();
    }
    s.answer_jobs_started += 1;
    s.active_answer_job = s.answer_jobs_started;
    s.state = TutorState::Answering;
    StartAnswerJob job{s.active_answer_job, question, s.resume_point};
    return Transition{s, {job}};
}

Result<Transition> on_answer_ready(TutorSession s, const AnswerReady& e) {
    if (s.state != TutorState::Answering || e.job_id != s.active_answer_job) return same(s);  // stale
    s.active_answer_job = 0;
    s.state = TutorState::AnswerPlaying;
    return Transition{s, {}};
}

Result<Transition> on_answer_failed(TutorSession s, const AnswerFailed& e) {
    if (s.state != TutorState::Answering || e.job_id != s.active_answer_job) return same(s);  // stale
    s.active_answer_job = 0;
    s.state = TutorState::Interrupted;  // the student may ask again or resume
    return Transition{s, {}};
}

Result<Transition> on_resume(TutorSession s, const TutorEvent& ev) {
    if (s.state != TutorState::Interrupted && s.state != TutorState::AnswerPlaying) return conflict(s, ev);
    if (s.after_lesson) {
        s.after_lesson = false;
        s.state = TutorState::Completed;
        return Transition{s, {}};
    }
    const Position at = *s.resume_point;  // is_consistent() guarantees it exists here
    s.resume_point.reset();
    s.current_segment = at.segment_index;
    s.state = playing_or_buffering(s);
    if (s.state == TutorState::Buffering && s.generation_finished) s.state = end_of_lesson_state(s);
    return Transition{s, {ResumeAt{at}}};
}

Result<Transition> on_retry(TutorSession s, const TutorEvent& ev) {
    if (s.state != TutorState::Failed) return conflict(s, ev);
    const std::uint64_t jobs = s.answer_jobs_started;  // ids keep growing across retries
    s = TutorSession{};
    s.answer_jobs_started = jobs;
    s.state = TutorState::Generating;
    return Transition{s, {StartGeneration{}}};
}

}  // namespace

std::string_view to_string(TutorState state) noexcept {
    for (const auto& n : kNames)
        if (n.state == state) return n.name;
    return "unknown";
}

std::optional<TutorState> tutor_state_from_string(std::string_view name) noexcept {
    for (const auto& n : kNames)
        if (n.name == name) return n.state;
    return std::nullopt;
}

std::string_view event_name(const TutorEvent& event) noexcept {
    struct Namer {
        std::string_view operator()(const LessonRequested&) const { return "create the lesson"; }
        std::string_view operator()(const SegmentReady&) const { return "accept a new segment"; }
        std::string_view operator()(const GenerationFinished&) const { return "finish generation"; }
        std::string_view operator()(const GenerationFailed&) const { return "fail generation"; }
        std::string_view operator()(const SegmentFinished&) const { return "finish a segment"; }
        std::string_view operator()(const Interrupt&) const { return "interrupt"; }
        std::string_view operator()(const Ask&) const { return "ask a question"; }
        std::string_view operator()(const AnswerReady&) const { return "play an answer"; }
        std::string_view operator()(const AnswerFailed&) const { return "fail an answer"; }
        std::string_view operator()(const Resume&) const { return "resume"; }
        std::string_view operator()(const Retry&) const { return "retry"; }
    };
    return std::visit(Namer{}, event);
}

Result<Transition> apply_event(const TutorSession& session, const TutorEvent& event) {
    struct Visitor {
        const TutorSession& s;
        const TutorEvent& ev;
        Result<Transition> operator()(const LessonRequested&) const {
            if (s.state != TutorState::Idle) return conflict(s, ev);
            TutorSession n = s;
            n.state = TutorState::Generating;
            return Transition{n, {StartGeneration{}}};
        }
        Result<Transition> operator()(const SegmentReady& e) const { return on_segment_ready(s, e, ev); }
        Result<Transition> operator()(const GenerationFinished&) const { return on_generation_finished(s, ev); }
        Result<Transition> operator()(const GenerationFailed&) const { return on_generation_failed(s, ev); }
        Result<Transition> operator()(const SegmentFinished& e) const { return on_segment_finished(s, e, ev); }
        Result<Transition> operator()(const Interrupt& e) const { return on_interrupt(s, e, ev); }
        Result<Transition> operator()(const Ask& e) const { return on_ask(s, e, ev); }
        Result<Transition> operator()(const AnswerReady& e) const { return on_answer_ready(s, e); }
        Result<Transition> operator()(const AnswerFailed& e) const { return on_answer_failed(s, e); }
        Result<Transition> operator()(const Resume&) const { return on_resume(s, ev); }
        Result<Transition> operator()(const Retry&) const { return on_retry(s, ev); }
    };
    return std::visit(Visitor{session, event}, event);
}

// Invariants (each one has a test):
//  1. segments_ready >= 0 and current_segment >= 0
//  2. active_answer_job != 0  <=>  state == Answering, and active <= answer_jobs_started
//  3. Playing: current_segment < segments_ready.   Buffering: current_segment == segments_ready
//  4. Generating / Idle: segments_ready == 0
//  5. generation_failed implies generation_finished
//  6. Completed: generation_finished and not failed;  Failed: generation_failed or nothing playable
//  7. Interrupted / Answering / AnswerPlaying: exactly one of resume_point, after_lesson is set;
//     in every other state both are empty
//  8. a resume_point is a valid place: 0 <= index <= segments_ready, offset >= 0
bool is_consistent(const TutorSession& s) noexcept {
    if (s.segments_ready < 0 || s.current_segment < 0) return false;
    const bool answering = s.state == TutorState::Answering;
    if ((s.active_answer_job != 0) != answering) return false;
    if (s.active_answer_job > s.answer_jobs_started) return false;
    switch (s.state) {
        case TutorState::Idle:
        case TutorState::Generating:
            if (s.segments_ready != 0 || s.generation_finished) return false;
            break;
        case TutorState::Playing:
            if (s.current_segment >= s.segments_ready) return false;
            break;
        case TutorState::Buffering:
            if (s.current_segment != s.segments_ready || s.generation_finished) return false;
            break;
        case TutorState::Completed:
            if (!s.generation_finished || s.generation_failed) return false;
            break;
        case TutorState::Failed:
            if (!s.generation_failed) return false;
            break;
        default:
            break;
    }
    if (s.generation_failed && !s.generation_finished) return false;
    const bool holds_place = s.state == TutorState::Interrupted || s.state == TutorState::Answering ||
                             s.state == TutorState::AnswerPlaying;
    if (holds_place) {
        if (s.resume_point.has_value() == s.after_lesson) return false;
    } else if (s.resume_point.has_value() || s.after_lesson) {
        return false;
    }
    if (s.resume_point) {
        if (s.resume_point->segment_index < 0 || s.resume_point->segment_index > s.segments_ready) return false;
        if (s.resume_point->offset_ms < 0) return false;
    }
    return true;
}

}  // namespace podclass
