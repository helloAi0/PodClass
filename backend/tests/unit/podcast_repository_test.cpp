#include <gtest/gtest.h>

#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::storage;

namespace {

struct Repo {
    std::int64_t clock = 1000;
    std::unique_ptr<SqliteLessonRepository> db;
    Repo() {
        SqliteOptions o;
        o.now = [this] { return clock++; };
        db = std::move(SqliteLessonRepository::open(o)).value();
    }
    static NewPodcast fresh(const std::string& id) {
        NewPodcast p;
        p.id = id;
        p.language = "en";
        p.host_count = 3;
        p.target_minutes = 5;
        p.voices = {"en-maya", "en-daniel", "en-eli"};
        return p;
    }
    static PodcastScript script(const std::string& title) {
        return {title, "en", {{HostRole::Presenter, "Hello and welcome."}, {HostRole::Expert, "Thanks for having me."}, {HostRole::Presenter, "Goodbye."}}};
    }
};

}  // namespace

TEST(PodcastRepository, SchemaIsAtLeastVersionFour) {
    Repo r;
    EXPECT_GE(r.db->schema_version(), 4);
}

TEST(PodcastRepository, CreateStartsGeneratingAndRejectsDuplicates) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_a")));
    auto rec = r.db->get_podcast("pod_a");
    ASSERT_TRUE(rec);
    EXPECT_EQ(rec->status, PodcastStatus::Generating);
    EXPECT_EQ(rec->voices.student, "en-eli");
    EXPECT_TRUE(rec->turns.empty());
    EXPECT_EQ(r.db->create_podcast(Repo::fresh("pod_a")).error().code, ErrorCode::Conflict);
    EXPECT_EQ(r.db->create_podcast(Repo::fresh("")).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(r.db->get_podcast("pod_zz").error().code, ErrorCode::NotFound);
}

TEST(PodcastRepository, GeneratedScriptMakesItReadyExactlyOnce) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_a")));
    ASSERT_TRUE(r.db->save_generated("pod_a", Repo::script("First")));
    auto rec = r.db->get_podcast("pod_a");
    ASSERT_TRUE(rec);
    EXPECT_EQ(rec->status, PodcastStatus::Ready);
    EXPECT_EQ(rec->title, "First");
    ASSERT_EQ(rec->turns.size(), 3U);
    EXPECT_EQ(rec->turns[1].speaker, HostRole::Expert);
    EXPECT_EQ(r.db->save_generated("pod_a", Repo::script("Again")).error().code, ErrorCode::Conflict);
    EXPECT_EQ(r.db->save_generated("pod_x", Repo::script("x")).error().code, ErrorCode::NotFound);
}

TEST(PodcastRepository, EditReplacesTurnsOnlyWhenReady) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_a")));
    EXPECT_EQ(r.db->replace_script("pod_a", Repo::script("x")).error().code, ErrorCode::Conflict);
    ASSERT_TRUE(r.db->save_generated("pod_a", Repo::script("First")));
    PodcastScript longer = Repo::script("Second");
    longer.turns.insert(longer.turns.begin() + 1, {HostRole::Student, "A new question."});
    ASSERT_TRUE(r.db->replace_script("pod_a", longer));
    auto rec = r.db->get_podcast("pod_a");
    ASSERT_TRUE(rec);
    EXPECT_EQ(rec->title, "Second");
    ASSERT_EQ(rec->turns.size(), 4U);
    EXPECT_EQ(rec->turns[1].text, "A new question.");
    EXPECT_GT(rec->updated_at, rec->created_at);
}

TEST(PodcastRepository, VoicesChangeOnlyWhenReady) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_a")));
    EXPECT_EQ(r.db->set_voices("pod_a", {"en-eli", "en-daniel", "en-maya"}).error().code, ErrorCode::Conflict);
    ASSERT_TRUE(r.db->save_generated("pod_a", Repo::script("First")));
    ASSERT_TRUE(r.db->set_voices("pod_a", {"en-eli", "en-daniel", "en-maya"}));
    EXPECT_EQ(r.db->get_podcast("pod_a")->voices.presenter, "en-eli");
}

TEST(PodcastRepository, FailureAndCancellationAreRecordedOnceAndLateOnesCannotUndoSuccess) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_f")));
    ASSERT_TRUE(r.db->finish_podcast("pod_f", PodcastStatus::Failed, Error{ErrorCode::ParseError, "bad"}));
    auto f = r.db->get_podcast("pod_f");
    EXPECT_EQ(f->status, PodcastStatus::Failed);
    EXPECT_EQ(f->error_code, "parse_error");
    EXPECT_EQ(r.db->finish_podcast("pod_f", PodcastStatus::Cancelled, std::nullopt).error().code, ErrorCode::Conflict);

    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_ok")));
    ASSERT_TRUE(r.db->save_generated("pod_ok", Repo::script("ok")));
    EXPECT_EQ(r.db->finish_podcast("pod_ok", PodcastStatus::Cancelled, std::nullopt).error().code, ErrorCode::Conflict);
    EXPECT_EQ(r.db->get_podcast("pod_ok")->status, PodcastStatus::Ready);
    EXPECT_EQ(r.db->finish_podcast("pod_nope", PodcastStatus::Failed, std::nullopt).error().code, ErrorCode::NotFound);
    EXPECT_EQ(r.db->finish_podcast("pod_ok", PodcastStatus::Ready, std::nullopt).error().code, ErrorCode::InvalidArgument);
}

TEST(PodcastRepository, ListIsNewestFirstWithCountsAndRemoveDeletesTurns) {
    Repo r;
    for (const char* id : {"pod_1", "pod_2", "pod_3"}) {
        ASSERT_TRUE(r.db->create_podcast(Repo::fresh(id)));
        ASSERT_TRUE(r.db->save_generated(id, Repo::script(id)));
    }
    auto list = r.db->list_podcasts(2, 0);
    ASSERT_TRUE(list);
    ASSERT_EQ(list->size(), 2U);
    EXPECT_EQ((*list)[0].id, "pod_3");
    EXPECT_EQ((*list)[0].turn_count, 3);
    EXPECT_EQ(r.db->list_podcasts(2, 2)->size(), 1U);
    ASSERT_TRUE(r.db->remove_podcast("pod_3"));
    EXPECT_EQ(r.db->remove_podcast("pod_3").error().code, ErrorCode::NotFound);
    EXPECT_EQ(r.db->list_podcasts(10, 0)->size(), 2U);
}

TEST(PodcastRepository, InterruptedEpisodesBecomeFailed) {
    Repo r;
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_a")));
    ASSERT_TRUE(r.db->create_podcast(Repo::fresh("pod_b")));
    ASSERT_TRUE(r.db->save_generated("pod_b", Repo::script("b")));
    EXPECT_EQ(*r.db->fail_interrupted_podcasts(), 1);
    EXPECT_EQ(r.db->get_podcast("pod_a")->status, PodcastStatus::Failed);
    EXPECT_EQ(r.db->get_podcast("pod_a")->error_message, "interrupted");
    EXPECT_EQ(r.db->get_podcast("pod_b")->status, PodcastStatus::Ready);
}
