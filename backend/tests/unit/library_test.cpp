#include <gtest/gtest.h>

#include <filesystem>

#include "api/api_gateway.hpp"
#include "api/library_routes.hpp"
#include "services/library_service.hpp"
#include "storage/audio_store.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "util/ids.hpp"

using namespace podclass;
using namespace podclass::storage;
using namespace podclass::services;
using nlohmann::json;

namespace {

StoredTurn question() {
    StoredTurn t;
    t.job_id = 1;
    t.question = "why?";
    t.style = "free";
    return t;
}

struct Rig {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / ("podclass_library_" + util::random_hex(10));
    std::shared_ptr<SqliteLessonRepository> db = std::move(SqliteLessonRepository::open({})).value();
    std::shared_ptr<AudioStore> store = std::make_shared<AudioStore>(dir);
    std::shared_ptr<LibraryService> library = std::make_shared<LibraryService>(db, db, db, db, store);
    ~Rig() { std::filesystem::remove_all(dir); }

    // Stores distinct audio bytes and returns the hash.
    std::string audio(const std::string& what) {
        const std::vector<std::uint8_t> bytes(what.begin(), what.end());
        return store->put(bytes, ".wav").value().hash;
    }
    bool exists(const std::string& hash) const { return store->path_for(hash, ".wav").has_value(); }

    std::string lesson(const std::vector<std::string>& hashes, bool finish = true) {
        const auto id = util::new_lesson_id();
        EXPECT_TRUE(db->create({id, "en", "undergraduate", ""}));
        int i = 0;
        for (const auto& h : hashes) {
            StoredSegment s;
            s.index = i++;
            s.display_text = "d";
            s.spoken_text = "s";
            s.audio_hash = h;
            s.duration_ms = 1000;
            EXPECT_TRUE(db->add_segment(id, s));
        }
        if (finish) {
            EXPECT_TRUE(db->finish(id, LessonStatus::Completed, std::nullopt));
        }
        return id;
    }
    std::string podcast(const std::vector<std::string>& turn_hashes, const std::string& episode) {
        const auto id = util::new_podcast_id();
        NewPodcast p;
        p.id = id;
        p.language = "en";
        p.host_count = 2;
        p.target_minutes = 1;
        p.voices = {"en-maya", "en-daniel", ""};
        EXPECT_TRUE(db->create_podcast(p));
        PodcastScript script{"t", "en", {}};
        for (std::size_t i = 0; i < turn_hashes.size(); ++i) {
            script.turns.push_back({i % 2 == 0 ? HostRole::Presenter : HostRole::Expert, "Words " + std::to_string(i)});
        }
        EXPECT_TRUE(db->save_generated(id, script));
        EXPECT_TRUE(db->begin_render(id));
        for (std::size_t i = 0; i < turn_hashes.size(); ++i) {
            EXPECT_TRUE(db->set_turn_audio(id, static_cast<int>(i), {turn_hashes[i], 500}));
        }
        EXPECT_TRUE(db->finish_render(id, RenderStatus::Done, episode, 5000, std::nullopt));
        return id;
    }
};

}  // namespace

TEST(AudioStoreRemove, DeletesOnceAndRejectsBadNames) {
    Rig r;
    const auto h = r.audio("one");
    ASSERT_TRUE(r.exists(h));
    EXPECT_EQ(r.store->remove(h, ".wav").value(), true);
    EXPECT_FALSE(r.exists(h));
    EXPECT_EQ(r.store->remove(h, ".wav").value(), false);
    EXPECT_EQ(r.store->remove("../etc/passwd", ".wav").error().code, ErrorCode::InvalidArgument);
}

TEST(AudioUsage, CountsSegmentsTutorAnswersPodcastTurnsAndEpisodes) {
    Rig r;
    const auto seg = r.audio("seg"), ans = r.audio("ans"), turn = r.audio("turn"), ep = r.audio("ep"), loose = r.audio("loose");
    const auto lsn = r.lesson({seg});
    ASSERT_TRUE(r.db->add_turn(lsn, question()));
    ASSERT_TRUE(r.db->finish_turn(lsn, 1, TurnOutcome{TurnStatus::Ready, "a", "a", ans, 300, ""}));
    r.podcast({turn}, ep);
    for (const auto& h : {seg, ans, turn, ep}) {
        EXPECT_TRUE(r.db->audio_in_use(h).value()) << h;
    }
    EXPECT_FALSE(r.db->audio_in_use(loose).value());
}

TEST(LibraryDelete, LessonRemovesRowsAnswersAndItsOwnAudioButKeepsSharedFiles) {
    Rig r;
    const auto own1 = r.audio("own1"), own2 = r.audio("own2"), shared = r.audio("shared"), answer = r.audio("answer");
    const auto a = r.lesson({own1, shared, own2});
    const auto b = r.lesson({shared});
    ASSERT_TRUE(r.db->add_turn(a, question()));
    ASSERT_TRUE(r.db->finish_turn(a, 1, TurnOutcome{TurnStatus::Ready, "x", "x", answer, 300, ""}));

    const auto report = r.library->delete_lesson(a);
    ASSERT_TRUE(report) << report.error().message;
    EXPECT_EQ(report->files_removed, 3);  // own1, own2, answer
    EXPECT_EQ(report->files_kept, 1);     // shared with lesson b
    EXPECT_EQ(r.db->get(a).error().code, ErrorCode::NotFound);
    EXPECT_EQ(r.db->turns(a)->size(), 0U);
    EXPECT_FALSE(r.exists(own1));
    EXPECT_FALSE(r.exists(own2));
    EXPECT_FALSE(r.exists(answer));
    EXPECT_TRUE(r.exists(shared));
    EXPECT_TRUE(r.db->get(b));

    const auto second = r.library->delete_lesson(b);
    ASSERT_TRUE(second);
    EXPECT_FALSE(r.exists(shared));  // the last user is gone, so the file goes
    EXPECT_EQ(r.library->delete_lesson(b).error().code, ErrorCode::NotFound);
}

TEST(LibraryDelete, ALessonStillBeingMadeOrWaitingForAnAnswerIsRefusedAndUntouched) {
    Rig r;
    const auto h = r.audio("x");
    const auto generating = r.lesson({h}, /*finish=*/false);
    EXPECT_EQ(r.library->delete_lesson(generating).error().code, ErrorCode::Conflict);
    EXPECT_TRUE(r.exists(h));

    const auto done = r.lesson({r.audio("y")});
    ASSERT_TRUE(r.db->add_turn(done, question()));  // stays pending
    EXPECT_EQ(r.library->delete_lesson(done).error().code, ErrorCode::Conflict);
    EXPECT_TRUE(r.db->get(done));
}

TEST(LibraryDelete, PodcastRemovesTurnsAndEpisodeFilesButNotOnesALessonShares) {
    Rig r;
    const auto t1 = r.audio("t1"), t2 = r.audio("t2"), ep = r.audio("episode"), shared = r.audio("shared");
    const auto lsn = r.lesson({shared});
    const auto pod = r.podcast({t1, t2, shared}, ep);
    const auto report = r.library->delete_podcast(pod);
    ASSERT_TRUE(report) << report.error().message;
    EXPECT_EQ(report->files_removed, 3);
    EXPECT_EQ(report->files_kept, 1);
    EXPECT_FALSE(r.exists(t1));
    EXPECT_FALSE(r.exists(ep));
    EXPECT_TRUE(r.exists(shared));
    EXPECT_TRUE(r.db->get(lsn));
    EXPECT_EQ(r.db->get_podcast(pod).error().code, ErrorCode::NotFound);
}

TEST(LibraryDelete, ARunningPodcastIsRefused) {
    Rig r;
    const auto id = util::new_podcast_id();
    NewPodcast p;
    p.id = id;
    p.language = "en";
    p.voices = {"en-maya", "en-daniel", "en-eli"};
    ASSERT_TRUE(r.db->create_podcast(p));
    EXPECT_EQ(r.library->delete_podcast(id).error().code, ErrorCode::Conflict);  // still generating
}

TEST(LibraryRoutes, DeleteReportsFilesAndValidatesIds) {
    Rig r;
    api::Router router;
    api::register_library_routes(router, r.library);
    api::GatewayOptions options;
    options.rate_burst = 1000;
    api::ApiGateway gateway(std::move(router), options);
    const auto call = [&](const std::string& path) {
        api::ApiRequest q;
        q.method = api::Method::Delete;
        q.path = path;
        q.client_ip = "1.2.3.4";
        q.request_id = "req_t";
        return gateway.handle(std::move(q));
    };
    const auto lsn = r.lesson({r.audio("a"), r.audio("b")});
    const auto ok = call("/api/v1/lessons/" + lsn);
    ASSERT_EQ(ok.status, 200) << ok.body;
    const auto body = json::parse(ok.body);
    EXPECT_EQ(body["deleted"], lsn);
    EXPECT_EQ(body["audio_files_removed"], 2);
    EXPECT_EQ(call("/api/v1/lessons/" + lsn).status, 404);
    EXPECT_EQ(call("/api/v1/lessons/not-an-id").status, 404);
    EXPECT_EQ(call("/api/v1/podcasts/lsn_0000000000000000").status, 404);
    EXPECT_EQ(call("/api/v1/lessons/" + r.lesson({r.audio("c")}, false)).status, 409);
}
