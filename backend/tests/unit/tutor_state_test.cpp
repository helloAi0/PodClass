#include <gtest/gtest.h>

#include <random>
#include <set>
#include <string>
#include <vector>

#include "domain/tutor_state.hpp"

using namespace podclass;

namespace {

// Applies an event that must succeed; fails the test otherwise.
TutorSession step(const TutorSession& s, const TutorEvent& e, std::vector<TutorEffect>* effects = nullptr) {
    auto r = apply_event(s, e);
    EXPECT_TRUE(r.has_value()) << event_name(e) << " in " << to_string(s.state) << ": "
                        << (r.has_value() ? "" : r.error().message);
    if (!r.has_value()) return s;
    EXPECT_TRUE(is_consistent(r.value().session)) << "after " << event_name(e);
    if (effects) *effects = r.value().effects;
    return r.value().session;
}

ErrorCode code_of(const TutorSession& s, const TutorEvent& e) {
    auto r = apply_event(s, e);
    EXPECT_FALSE(r.has_value()) << event_name(e) << " should be rejected in " << to_string(s.state);
    return r.has_value() ? ErrorCode::Internal : r.error().code;
}

// Idle -> Generating -> Playing(segment 0) with `ready` segments made, lesson still generating.
TutorSession playing(int ready = 3) {
    TutorSession s;
    s = step(s, LessonRequested{});
    for (int i = 0; i < ready; ++i) s = step(s, SegmentReady{i});
    return s;
}

TutorSession interrupted_at(int segment, int offset, int ready = 3) {
    TutorSession s = playing(ready);
    for (int i = 0; i < segment; ++i) s = step(s, SegmentFinished{i});
    return step(s, Interrupt{segment, offset});
}

template <class T>
const T* effect_of(const std::vector<TutorEffect>& effects) {
    for (const auto& e : effects)
        if (const T* p = std::get_if<T>(&e)) return p;
    return nullptr;
}

}  // namespace

TEST(TutorState, NamesRoundTrip) {
    for (auto st : {TutorState::Idle, TutorState::Generating, TutorState::Playing, TutorState::Buffering,
                    TutorState::Interrupted, TutorState::Answering, TutorState::AnswerPlaying,
                    TutorState::Completed, TutorState::Failed}) {
        auto back = tutor_state_from_string(to_string(st));
        ASSERT_TRUE(back.has_value());
        EXPECT_EQ(*back, st);
    }
    EXPECT_FALSE(tutor_state_from_string("nonsense").has_value());
}

// ---- The edges of the diagram, one by one ----------------------------------

TEST(TutorState, CreatingALessonStartsGeneration) {
    std::vector<TutorEffect> fx;
    TutorSession s = step(TutorSession{}, LessonRequested{}, &fx);
    EXPECT_EQ(s.state, TutorState::Generating);
    EXPECT_NE(effect_of<StartGeneration>(fx), nullptr);
}

TEST(TutorState, TheFirstSegmentStartsPlaying) {
    TutorSession s = step(TutorSession{}, LessonRequested{});
    s = step(s, SegmentReady{0});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 0);
}

TEST(TutorState, ANonRetryableErrorWhileGeneratingFails) {
    TutorSession s = step(TutorSession{}, LessonRequested{});
    s = step(s, GenerationFailed{});
    EXPECT_EQ(s.state, TutorState::Failed);
}

TEST(TutorState, FinishingASegmentMovesToTheNextOneWhenItIsReady) {
    TutorSession s = playing(3);
    s = step(s, SegmentFinished{0});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 1);
}

TEST(TutorState, FinishingTheLastReadySegmentBuffersUntilTheNextArrives) {
    TutorSession s = playing(1);
    s = step(s, SegmentFinished{0});
    EXPECT_EQ(s.state, TutorState::Buffering);
    s = step(s, SegmentReady{1});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 1);
}

TEST(TutorState, FinishingTheLastSegmentOfAFinishedLessonCompletes) {
    TutorSession s = playing(2);
    s = step(s, GenerationFinished{});
    s = step(s, SegmentFinished{0});
    s = step(s, SegmentFinished{1});
    EXPECT_EQ(s.state, TutorState::Completed);
}

TEST(TutorState, GenerationFinishingWhileBufferingCompletes) {
    TutorSession s = playing(1);
    s = step(s, SegmentFinished{0});
    ASSERT_EQ(s.state, TutorState::Buffering);
    s = step(s, GenerationFinished{});
    EXPECT_EQ(s.state, TutorState::Completed);
}

TEST(TutorState, InterruptStoresTheExactPlace) {
    TutorSession s = interrupted_at(1, 4200);
    EXPECT_EQ(s.state, TutorState::Interrupted);
    ASSERT_TRUE(s.resume_point.has_value());
    EXPECT_EQ(*s.resume_point, (Position{1, 4200}));
}

TEST(TutorState, InterruptWhileBufferingResumesAtTheStartOfTheAwaitedSegment) {
    TutorSession s = playing(1);
    s = step(s, SegmentFinished{0});
    ASSERT_EQ(s.state, TutorState::Buffering);
    s = step(s, Interrupt{1, 123});  // the client waits for segment 1; nothing is playing, so offset 0
    ASSERT_TRUE(s.resume_point.has_value());
    EXPECT_EQ(*s.resume_point, (Position{1, 0}));
}

TEST(TutorState, InterruptWhileBufferingAfterGoingBackKeepsTheEarlierPlace) {
    TutorSession s = playing(2);
    s = step(s, SegmentFinished{0});
    s = step(s, SegmentFinished{1});
    ASSERT_EQ(s.state, TutorState::Buffering);
    s = step(s, Interrupt{0, 5000});  // the student pressed "play from here" on part 1 meanwhile
    EXPECT_EQ(*s.resume_point, (Position{0, 5000}));
    s = step(s, Resume{});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 0);
}

TEST(TutorState, TheClientMayInterruptAnyExistingSegmentAfterJumpingAround) {
    TutorSession s = playing(4);       // the server never saw the student press Next twice
    s = step(s, Interrupt{2, 1500});
    EXPECT_EQ(*s.resume_point, (Position{2, 1500}));
    s = step(s, Resume{});
    EXPECT_EQ(s.current_segment, 2);
}

TEST(TutorState, FinishingASegmentTheServerDidNotExpectResynchronises) {
    TutorSession s = playing(3);
    s = step(s, GenerationFinished{});
    s = step(s, SegmentFinished{2});   // the student skipped ahead and finished the last part
    EXPECT_EQ(s.state, TutorState::Completed);
}

TEST(TutorState, ResumeWithoutAQuestionReturnsTheStoredPositionNeverAGuess) {
    TutorSession s = interrupted_at(2, 777);
    std::vector<TutorEffect> fx;
    s = step(s, Resume{}, &fx);
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 2);
    EXPECT_FALSE(s.resume_point.has_value());
    const auto* at = effect_of<ResumeAt>(fx);
    ASSERT_NE(at, nullptr);
    EXPECT_EQ(at->position, (Position{2, 777}));
}

TEST(TutorState, ResumeToASegmentNotMadeYetBuffers) {
    TutorSession s = playing(1);
    s = step(s, SegmentFinished{0});
    s = step(s, Interrupt{1, 0});  // waiting for segment 1
    s = step(s, Resume{});
    EXPECT_EQ(s.state, TutorState::Buffering);
    s = step(s, SegmentReady{1});
    EXPECT_EQ(s.state, TutorState::Playing);
}

TEST(TutorState, ASegmentArrivingWhileInterruptedIsKeptAndResumeStillGoesToTheStoredPlace) {
    TutorSession s = interrupted_at(0, 500, 1);
    s = step(s, SegmentReady{1});
    s = step(s, Resume{});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 0);
    EXPECT_EQ(s.segments_ready, 2);
}

TEST(TutorState, AskingStartsAnAnswerJobAboutTheInterruptedPlace) {
    TutorSession s = interrupted_at(1, 900);
    std::vector<TutorEffect> fx;
    s = step(s, Ask{"  Why do we subtract the gradient?  "}, &fx);
    EXPECT_EQ(s.state, TutorState::Answering);
    const auto* job = effect_of<StartAnswerJob>(fx);
    ASSERT_NE(job, nullptr);
    EXPECT_EQ(job->job_id, 1U);
    EXPECT_EQ(job->question, "Why do we subtract the gradient?");
    ASSERT_TRUE(job->about.has_value());
    EXPECT_EQ(*job->about, (Position{1, 900}));
}

TEST(TutorState, AnAnswerThatArrivesPlaysAndResumeContinuesTheLesson) {
    TutorSession s = interrupted_at(1, 900);
    s = step(s, Ask{"why?"});
    s = step(s, AnswerReady{1});
    EXPECT_EQ(s.state, TutorState::AnswerPlaying);
    s = step(s, Resume{});
    EXPECT_EQ(s.state, TutorState::Playing);
    EXPECT_EQ(s.current_segment, 1);
}

TEST(TutorState, AFollowUpQuestionGoesThroughInterruptAgain) {
    TutorSession s = interrupted_at(1, 900);
    s = step(s, Ask{"why?"});
    s = step(s, AnswerReady{1});
    s = step(s, Interrupt{0, 0});  // the numbers are ignored: the place is already stored
    EXPECT_EQ(s.state, TutorState::Interrupted);
    EXPECT_EQ(*s.resume_point, (Position{1, 900}));
    std::vector<TutorEffect> fx;
    s = step(s, Ask{"and then?"}, &fx);
    EXPECT_EQ(effect_of<StartAnswerJob>(fx)->job_id, 2U);
}

TEST(TutorState, AnAnswerThatFailsLetsTheStudentAskAgainOrResume) {
    TutorSession s = interrupted_at(0, 100);
    s = step(s, Ask{"why?"});
    s = step(s, AnswerFailed{1});
    EXPECT_EQ(s.state, TutorState::Interrupted);
    EXPECT_EQ(*s.resume_point, (Position{0, 100}));
}

TEST(TutorState, AQuestionAfterTheLessonIsAnsweredAndThenReturnsToCompleted) {
    TutorSession s = playing(1);
    s = step(s, GenerationFinished{});
    s = step(s, SegmentFinished{0});
    ASSERT_EQ(s.state, TutorState::Completed);
    std::vector<TutorEffect> fx;
    s = step(s, Ask{"summarise"}, &fx);
    EXPECT_EQ(s.state, TutorState::Answering);
    EXPECT_FALSE(effect_of<StartAnswerJob>(fx)->about.has_value());
    s = step(s, AnswerReady{1});
    s = step(s, Resume{});
    EXPECT_EQ(s.state, TutorState::Completed);
    EXPECT_FALSE(s.after_lesson);
}

TEST(TutorState, RetryRestartsGenerationFromScratch) {
    TutorSession s = step(TutorSession{}, LessonRequested{});
    s = step(s, GenerationFailed{});
    std::vector<TutorEffect> fx;
    s = step(s, Retry{}, &fx);
    EXPECT_EQ(s.state, TutorState::Generating);
    EXPECT_EQ(s.segments_ready, 0);
    EXPECT_FALSE(s.generation_failed);
    EXPECT_NE(effect_of<StartGeneration>(fx), nullptr);
}

// ---- Interrupting twice quickly (Phase 5 acceptance criterion) -------------

TEST(TutorState, InterruptingWhileAnsweringCancelsThatAnswerJob) {
    TutorSession s = interrupted_at(1, 900);
    s = step(s, Ask{"first question"});
    std::vector<TutorEffect> fx;
    s = step(s, Interrupt{1, 900}, &fx);
    EXPECT_EQ(s.state, TutorState::Interrupted);
    const auto* cancel = effect_of<CancelAnswerJob>(fx);
    ASSERT_NE(cancel, nullptr);
    EXPECT_EQ(cancel->job_id, 1U);
    EXPECT_EQ(s.active_answer_job, 0U);
}

TEST(TutorState, TheCancelledAnswerArrivingLateIsIgnoredSoThereIsNoDuplicateAnswer) {
    TutorSession s = interrupted_at(1, 900);
    s = step(s, Ask{"first"});
    s = step(s, Interrupt{1, 900});
    s = step(s, Ask{"second"});  // job 2
    const TutorSession before = s;
    s = step(s, AnswerReady{1});  // the old job finished anyway
    EXPECT_EQ(s, before);
    s = step(s, AnswerReady{2});
    EXPECT_EQ(s.state, TutorState::AnswerPlaying);
}

TEST(TutorState, AStaleAnswerFailureIsIgnoredToo) {
    TutorSession s = interrupted_at(1, 900);
    s = step(s, Ask{"first"});
    s = step(s, Interrupt{1, 900});
    const TutorSession before = s;
    EXPECT_EQ(step(s, AnswerFailed{1}), before);
}

TEST(TutorState, ADoubleTapOnInterruptChangesNothing) {
    TutorSession s = interrupted_at(1, 900);
    std::vector<TutorEffect> fx;
    TutorSession again = step(s, Interrupt{1, 950}, &fx);
    EXPECT_EQ(again, s);  // the first stored place wins
    EXPECT_TRUE(fx.empty());
}

// ---- Rejections ------------------------------------------------------------

TEST(TutorState, EventsInTheWrongStateAreConflicts) {
    const TutorSession idle;
    EXPECT_EQ(code_of(idle, Interrupt{0, 0}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(idle, Resume{}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(idle, Ask{"q"}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(idle, SegmentReady{0}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(idle, Retry{}), ErrorCode::Conflict);

    const TutorSession p = playing();
    EXPECT_EQ(code_of(p, LessonRequested{}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(p, Resume{}), ErrorCode::Conflict);
    EXPECT_EQ(code_of(p, Ask{"q"}), ErrorCode::Conflict);  // must interrupt first
    EXPECT_EQ(code_of(p, Retry{}), ErrorCode::Conflict);

    const TutorSession gen = step(TutorSession{}, LessonRequested{});
    EXPECT_EQ(code_of(gen, Interrupt{0, 0}), ErrorCode::Conflict);  // nothing is playing yet
    EXPECT_EQ(code_of(gen, SegmentFinished{0}), ErrorCode::Conflict);

    TutorSession answering = step(interrupted_at(0, 0), Ask{"q"});
    EXPECT_EQ(code_of(answering, Resume{}), ErrorCode::Conflict);  // interrupt first
    EXPECT_EQ(code_of(answering, Ask{"q2"}), ErrorCode::Conflict);
}

TEST(TutorState, ARejectedEventLeavesTheSessionUntouched) {
    const TutorSession p = playing();
    const TutorSession copy = p;
    (void)apply_event(p, Resume{});
    EXPECT_EQ(p, copy);  // apply_event() takes const&: it cannot change it, and returns a new value
}

TEST(TutorState, BadArgumentsAreRejected) {
    const TutorSession p = playing();
    EXPECT_EQ(code_of(p, Interrupt{3, 0}), ErrorCode::InvalidArgument);   // no such segment (3 exist: 0..2)
    EXPECT_EQ(code_of(p, Interrupt{-1, 0}), ErrorCode::InvalidArgument);
    EXPECT_EQ(code_of(p, Interrupt{0, -5}), ErrorCode::InvalidArgument);  // negative offset
    EXPECT_EQ(code_of(p, SegmentFinished{3}), ErrorCode::InvalidArgument);
    EXPECT_EQ(code_of(p, SegmentFinished{-1}), ErrorCode::InvalidArgument);
    EXPECT_EQ(code_of(p, SegmentReady{7}), ErrorCode::InvalidArgument);   // gap
    EXPECT_EQ(code_of(p, SegmentReady{-1}), ErrorCode::InvalidArgument);

    const TutorSession i = interrupted_at(0, 0);
    EXPECT_EQ(code_of(i, Ask{"   \n "}), ErrorCode::InvalidArgument);
    EXPECT_EQ(code_of(i, Ask{std::string(kMaxQuestionBytes + 1, 'x')}), ErrorCode::InvalidArgument);
}

TEST(TutorState, ADuplicateSegmentReadyIsHarmless) {
    const TutorSession p = playing(2);
    EXPECT_EQ(step(p, SegmentReady{1}), p);
}

TEST(TutorState, ALessonWithNoSegmentsCannotFinish) {
    const TutorSession gen = step(TutorSession{}, LessonRequested{});
    EXPECT_EQ(code_of(gen, GenerationFinished{}), ErrorCode::Conflict);
}

// ---- A failure in the middle of a lesson -----------------------------------

TEST(TutorState, MidLessonFailureLetsTheStudentFinishWhatExistsThenFails) {
    TutorSession s = playing(2);
    s = step(s, GenerationFailed{});
    EXPECT_EQ(s.state, TutorState::Playing);
    s = step(s, SegmentFinished{0});
    s = step(s, SegmentFinished{1});
    EXPECT_EQ(s.state, TutorState::Failed);
}

TEST(TutorState, FailureWhileBufferingFailsAtOnce) {
    TutorSession s = playing(1);
    s = step(s, SegmentFinished{0});
    s = step(s, GenerationFailed{});
    EXPECT_EQ(s.state, TutorState::Failed);
}

// ---- Persistence helper ----------------------------------------------------

TEST(TutorState, ConsistencyCheckRejectsCorruptSessions) {
    TutorSession s = playing(2);
    ASSERT_TRUE(is_consistent(s));
    TutorSession bad = s;
    bad.current_segment = 5;  // Playing beyond what exists
    EXPECT_FALSE(is_consistent(bad));
    bad = s;
    bad.active_answer_job = 1;  // a job without Answering
    EXPECT_FALSE(is_consistent(bad));
    bad = interrupted_at(0, 10);
    bad.resume_point.reset();  // Interrupted without a place
    EXPECT_FALSE(is_consistent(bad));
    bad = interrupted_at(0, 10);
    bad.resume_point->offset_ms = -1;
    EXPECT_FALSE(is_consistent(bad));
}

// ---- Exhaustive and random exploration -------------------------------------

namespace {
std::string key_of(const TutorSession& s) {
    return std::string(to_string(s.state)) + "|" + std::to_string(s.segments_ready) + "|" +
           std::to_string(s.generation_finished) + std::to_string(s.generation_failed) + "|" +
           std::to_string(s.current_segment) + "|" +
           (s.resume_point ? std::to_string(s.resume_point->segment_index) + ":" + std::to_string(s.resume_point->offset_ms)
                           : std::string("-")) +
           "|" + std::to_string(s.after_lesson) + "|" + std::to_string(s.answer_jobs_started) + "|" +
           std::to_string(s.active_answer_job);
}

std::vector<TutorEvent> all_events() {
    return {LessonRequested{}, SegmentReady{0}, SegmentReady{1}, SegmentReady{2}, SegmentReady{3},
            GenerationFinished{}, GenerationFailed{}, SegmentFinished{0}, SegmentFinished{1}, SegmentFinished{2},
            SegmentFinished{3}, Interrupt{0, 0}, Interrupt{1, 1500}, Interrupt{2, 10}, Interrupt{3, 0},
            Ask{"why?"}, Ask{""}, AnswerReady{1}, AnswerReady{2}, AnswerReady{9}, AnswerFailed{1},
            AnswerFailed{2}, Resume{}, Retry{}};
}
}  // namespace

TEST(TutorState, EveryEventInEveryReachableStateEndsConsistentOrRejected) {
    // Breadth-first search over all sessions reachable with the events above (bounded).
    std::vector<TutorSession> frontier{TutorSession{}};
    std::set<std::string> seen{key_of(TutorSession{})};
    std::set<TutorState> states_reached{TutorState::Idle};
    const auto events = all_events();
    std::size_t checked = 0;
    while (!frontier.empty() && seen.size() < 5000) {
        std::vector<TutorSession> next;
        for (const auto& s : frontier) {
            for (const auto& e : events) {
                auto r = apply_event(s, e);
                ++checked;
                if (!r.has_value()) {
                    EXPECT_TRUE(r.error().code == ErrorCode::Conflict || r.error().code == ErrorCode::InvalidArgument);
                    continue;
                }
                const TutorSession& n = r.value().session;
                ASSERT_TRUE(is_consistent(n)) << to_string(s.state) << " + " << event_name(e) << " -> "
                                              << to_string(n.state);
                states_reached.insert(n.state);
                if (seen.insert(key_of(n)).second) next.push_back(n);
            }
        }
        frontier = std::move(next);
    }
    EXPECT_GT(seen.size(), 50U);
    EXPECT_GT(checked, 1000U);
    // Every one of the nine states was reached.
    for (auto st : {TutorState::Idle, TutorState::Generating, TutorState::Playing, TutorState::Buffering,
                    TutorState::Interrupted, TutorState::Answering, TutorState::AnswerPlaying,
                    TutorState::Completed, TutorState::Failed}) {
        EXPECT_TRUE(states_reached.count(st) == 1) << to_string(st);
    }
}

TEST(TutorState, ARandomWalkOfTwentyThousandEventsNeverBreaksAnInvariant) {
    std::mt19937 rng(12345);
    const auto events = all_events();
    TutorSession s;
    std::uint64_t last_jobs = 0;
    for (int i = 0; i < 20000; ++i) {
        const auto& e = events[rng() % events.size()];
        auto r = apply_event(s, e);
        if (r.has_value()) s = r.value().session;
        ASSERT_TRUE(is_consistent(s)) << "step " << i;
        ASSERT_GE(s.answer_jobs_started, last_jobs) << "job ids must never go backwards";
        last_jobs = s.answer_jobs_started;
    }
}
