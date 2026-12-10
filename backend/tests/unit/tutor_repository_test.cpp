#include <gtest/gtest.h>

#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::storage;

namespace {

struct Repo {
    std::unique_ptr<SqliteLessonRepository> db;
    Repo() { db = std::move(SqliteLessonRepository::open({})).value(); }
    void lesson(const std::string& id) { ASSERT_TRUE(db->create({id, "en", "undergraduate", ""}).has_value()); }
};

TutorSession interrupted() {
    TutorSession s;
    s.state = TutorState::Interrupted;
    s.segments_ready = 3;
    s.generation_finished = true;
    s.current_segment = 1;
    s.resume_point = Position{1, 4200};
    s.answer_jobs_started = 2;
    return s;
}

}  // namespace

TEST(TutorRepository, SchemaIsAtLeastVersionTwo) {
    Repo r;
    EXPECT_GE(r.db->schema_version(), 2);
}

TEST(TutorRepository, NoSessionYetIsNullopt) {
    Repo r;
    r.lesson("lsn_a");
    auto s = r.db->load_session("lsn_a");
    ASSERT_TRUE(s.has_value());
    EXPECT_FALSE(s->has_value());
}

TEST(TutorRepository, ASessionRoundTripsExactly) {
    Repo r;
    r.lesson("lsn_a");
    ASSERT_TRUE(r.db->save_session("lsn_a", interrupted()).has_value());
    auto loaded = r.db->load_session("lsn_a");
    ASSERT_TRUE(loaded.has_value());
    ASSERT_TRUE(loaded->has_value());
    EXPECT_EQ(**loaded, interrupted());
}

TEST(TutorRepository, SavingAgainReplacesTheSession) {
    Repo r;
    r.lesson("lsn_a");
    ASSERT_TRUE(r.db->save_session("lsn_a", interrupted()).has_value());
    TutorSession playing;
    playing.state = TutorState::Playing;
    playing.segments_ready = 1;
    ASSERT_TRUE(r.db->save_session("lsn_a", playing).has_value());
    EXPECT_EQ(**r.db->load_session("lsn_a"), playing);
}

TEST(TutorRepository, ASessionForAMissingLessonIsNotFound) {
    Repo r;
    auto saved = r.db->save_session("lsn_missing", interrupted());
    ASSERT_FALSE(saved.has_value());
    EXPECT_EQ(saved.error().code, ErrorCode::NotFound);
}

TEST(TutorRepository, AnInconsistentSessionIsRefused) {
    Repo r;
    r.lesson("lsn_a");
    TutorSession bad = interrupted();
    bad.resume_point.reset();  // Interrupted without a place
    auto saved = r.db->save_session("lsn_a", bad);
    ASSERT_FALSE(saved.has_value());
    EXPECT_EQ(saved.error().code, ErrorCode::InvalidArgument);
}

TEST(TutorRepository, SessionsCanBeFoundByState) {
    Repo r;
    r.lesson("lsn_a");
    ASSERT_TRUE(r.db->save_session("lsn_a", interrupted()).has_value());
    auto ids = r.db->lessons_in_state(TutorState::Interrupted);
    ASSERT_TRUE(ids.has_value());
    ASSERT_EQ(ids->size(), 1U);
    EXPECT_EQ((*ids)[0], "lsn_a");
    EXPECT_TRUE(r.db->lessons_in_state(TutorState::Answering)->empty());
}

TEST(TutorRepository, TurnsAreStoredAndFinishedExactlyOnce) {
    Repo r;
    r.lesson("lsn_a");
    StoredTurn t;
    t.job_id = 1;
    t.question = "Why?";
    t.style = "free";
    t.about_segment = 1;
    t.about_offset_ms = 4200;
    ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    EXPECT_EQ(r.db->add_turn("lsn_a", t).error().code, ErrorCode::Conflict);

    TurnOutcome ready{TurnStatus::Ready, "shown", "spoken", std::string(64, 'a'), 3100, ""};
    ASSERT_TRUE(r.db->finish_turn("lsn_a", 1, ready).has_value());
    // A late result cannot overwrite the first outcome.
    EXPECT_EQ(r.db->finish_turn("lsn_a", 1, {TurnStatus::Cancelled, "", "", "", 0, ""}).error().code,
              ErrorCode::Conflict);
    EXPECT_EQ(r.db->finish_turn("lsn_a", 9, ready).error().code, ErrorCode::NotFound);

    auto turns = r.db->turns("lsn_a");
    ASSERT_TRUE(turns.has_value());
    ASSERT_EQ(turns->size(), 1U);
    EXPECT_EQ((*turns)[0].status, TurnStatus::Ready);
    EXPECT_EQ((*turns)[0].answer_spoken, "spoken");
    EXPECT_EQ((*turns)[0].about_offset_ms, 4200);
    EXPECT_EQ((*turns)[0].duration_ms, 3100);
}

TEST(TutorRepository, TurnsComeBackInJobOrder) {
    Repo r;
    r.lesson("lsn_a");
    for (std::uint64_t id : {3U, 1U, 2U}) {
        StoredTurn t;
        t.job_id = id;
        t.question = "q" + std::to_string(id);
        t.style = "free";
        ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    }
    auto turns = r.db->turns("lsn_a");
    ASSERT_EQ(turns->size(), 3U);
    EXPECT_EQ((*turns)[0].job_id, 1U);
    EXPECT_EQ((*turns)[2].job_id, 3U);
}

TEST(TutorRepository, PendingTurnsCanBeFailedAfterACrash) {
    Repo r;
    r.lesson("lsn_a");
    StoredTurn t;
    t.job_id = 1;
    t.question = "q";
    t.style = "free";
    ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    t.job_id = 2;
    ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    ASSERT_TRUE(r.db->finish_turn("lsn_a", 2, {TurnStatus::Ready, "a", "a", "", 0, ""}).has_value());
    EXPECT_EQ(*r.db->fail_pending_turns(), 1);
    auto turns = *r.db->turns("lsn_a");
    EXPECT_EQ(turns[0].status, TurnStatus::Failed);
    EXPECT_EQ(turns[0].error_message, "interrupted");
    EXPECT_EQ(turns[1].status, TurnStatus::Ready);
}

TEST(TutorRepository, QuestionsAreStoredAsDataNeverExecuted) {
    Repo r;
    r.lesson("lsn_a");
    StoredTurn t;
    t.job_id = 1;
    t.question = "'); DROP TABLE tutor_turns; --";
    t.style = "free";
    ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    EXPECT_EQ((*r.db->turns("lsn_a"))[0].question, "'); DROP TABLE tutor_turns; --");
}

TEST(TutorRepository, DeletingALessonDeletesItsTutorData) {
    Repo r;
    r.lesson("lsn_a");
    ASSERT_TRUE(r.db->save_session("lsn_a", interrupted()).has_value());
    StoredTurn t;
    t.job_id = 1;
    t.question = "q";
    t.style = "free";
    ASSERT_TRUE(r.db->add_turn("lsn_a", t).has_value());
    ASSERT_TRUE(r.db->remove("lsn_a").has_value());
    EXPECT_TRUE(r.db->turns("lsn_a")->empty());
    EXPECT_TRUE(r.db->lessons_in_state(TutorState::Interrupted)->empty());
}
