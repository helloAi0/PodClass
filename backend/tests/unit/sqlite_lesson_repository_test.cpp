#include "storage/sqlite_lesson_repository.hpp"

#include <SQLiteCpp/SQLiteCpp.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

using namespace podclass;
using namespace podclass::storage;

namespace {

std::unique_ptr<SqliteLessonRepository> memory_repo(std::int64_t* clock = nullptr) {
    SqliteOptions options;
    if (clock != nullptr) {
        options.now = [clock] { return *clock; };
    }
    auto repo = SqliteLessonRepository::open(std::move(options));
    EXPECT_TRUE(repo.has_value());
    return std::move(repo).value();
}

StoredSegment segment(int index, SegmentKind kind = SegmentKind::Intuition) {
    return {index,
            kind,
            "show " + std::to_string(index),
            "say " + std::to_string(index),
            std::string(64, 'a'),
            1500};
}

struct TempFile {
    std::filesystem::path path;
    explicit TempFile(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        clean();
    }
    ~TempFile() { clean(); }
    void clean() const {
        std::error_code ec;
        for (const char* suffix : {"", "-wal", "-shm"}) {
            std::filesystem::remove(path.string() + suffix, ec);
        }
    }
};

}  // namespace

TEST(SqliteLessonRepository, TheVoiceIsStoredWithTheLesson) {
    auto repo = std::move(SqliteLessonRepository::open({})).value();
    ASSERT_TRUE(repo->create({"lsn_v", "hi", "school", "hi-ravi"}));
    ASSERT_TRUE(repo->create({"lsn_w", "en", "school", ""}));
    EXPECT_EQ(repo->get("lsn_v")->voice, "hi-ravi");
    EXPECT_EQ(repo->get("lsn_w")->voice, "");  // old rows and "default" stay empty
}

TEST(SqliteRepo, MigratesAFreshDatabaseToTheLatestVersion) {
    auto repo = memory_repo();
    EXPECT_EQ(repo->schema_version(), SqliteLessonRepository::latest_schema_version());
    EXPECT_GE(repo->schema_version(), 1);
}

TEST(SqliteRepo, CreateGetRoundTripWithSegmentsInOrder) {
    std::int64_t now = 1000;
    auto repo = memory_repo(&now);
    ASSERT_TRUE(repo->create({"lsn_1", "hi", "school", ""}));
    ASSERT_TRUE(repo->set_title("lsn_1", "न्यूटन का नियम"));  // Devanagari survives
    now = 1005;
    ASSERT_TRUE(repo->add_segment("lsn_1", segment(1)));  // out of order on purpose
    ASSERT_TRUE(repo->add_segment("lsn_1", segment(0, SegmentKind::Introduction)));

    const auto got = repo->get("lsn_1");
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->status, LessonStatus::Generating);
    EXPECT_EQ(got->title, "न्यूटन का नियम");
    EXPECT_EQ(got->language, "hi");
    EXPECT_EQ(got->created_at, 1000);
    EXPECT_EQ(got->updated_at, 1005);
    ASSERT_EQ(got->segments.size(), 2U);
    EXPECT_EQ(got->segments[0].index, 0);
    EXPECT_EQ(got->segments[0].kind, SegmentKind::Introduction);
    EXPECT_EQ(got->segments[1].spoken_text, "say 1");
    EXPECT_EQ(got->segments[1].audio_hash, std::string(64, 'a'));
    EXPECT_EQ(got->segments[1].duration_ms, 1500);
}

TEST(SqliteRepo, DuplicatesAndMissingLessonsGetPreciseErrors) {
    auto repo = memory_repo();
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    EXPECT_EQ(repo->create({"lsn_1", "en", "school", ""}).error().code, ErrorCode::Conflict);
    EXPECT_EQ(repo->create({"", "en", "school", ""}).error().code, ErrorCode::InvalidArgument);
    ASSERT_TRUE(repo->add_segment("lsn_1", segment(0)));
    EXPECT_EQ(repo->add_segment("lsn_1", segment(0)).error().code, ErrorCode::Conflict);
    EXPECT_EQ(repo->add_segment("nope", segment(0)).error().code, ErrorCode::NotFound);
    EXPECT_EQ(repo->add_segment("lsn_1", segment(-1)).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(repo->set_title("nope", "x").error().code, ErrorCode::NotFound);
    EXPECT_EQ(repo->get("nope").error().code, ErrorCode::NotFound);
    EXPECT_EQ(repo->remove("nope").error().code, ErrorCode::NotFound);
}

TEST(SqliteRepo, FinishHappensExactlyOnce) {
    auto repo = memory_repo();
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    ASSERT_TRUE(repo->finish("lsn_1", LessonStatus::Completed, std::nullopt));
    EXPECT_EQ(repo->get("lsn_1")->status, LessonStatus::Completed);
    // A late cancel or failure cannot undo a success.
    EXPECT_EQ(repo->finish("lsn_1", LessonStatus::Cancelled, std::nullopt).error().code,
              ErrorCode::Conflict);
    EXPECT_EQ(repo->get("lsn_1")->status, LessonStatus::Completed);
    EXPECT_EQ(repo->finish("lsn_1", LessonStatus::Generating, std::nullopt).error().code,
              ErrorCode::InvalidArgument);
    EXPECT_EQ(repo->finish("nope", LessonStatus::Failed, std::nullopt).error().code,
              ErrorCode::NotFound);
}

TEST(SqliteRepo, FailedLessonKeepsItsError) {
    auto repo = memory_repo();
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    ASSERT_TRUE(repo->finish("lsn_1", LessonStatus::Failed,
                             Error{ErrorCode::RateLimited, "free tier exhausted"}));
    const auto got = repo->get("lsn_1");
    EXPECT_EQ(got->status, LessonStatus::Failed);
    EXPECT_EQ(got->error_code, "rate_limited");
    EXPECT_EQ(got->error_message, "free tier exhausted");
}

TEST(SqliteRepo, ListIsNewestFirstWithCountsAndPaging) {
    std::int64_t now = 100;
    auto repo = memory_repo(&now);
    for (int i = 0; i < 5; ++i) {
        now = 100 + i;
        ASSERT_TRUE(repo->create({"lsn_" + std::to_string(i), "en", "school", ""}));
    }
    ASSERT_TRUE(repo->add_segment("lsn_4", segment(0)));
    ASSERT_TRUE(repo->add_segment("lsn_4", segment(1)));

    const auto page1 = repo->list(2, 0);
    ASSERT_TRUE(page1.has_value());
    ASSERT_EQ(page1->size(), 2U);
    EXPECT_EQ((*page1)[0].id, "lsn_4");
    EXPECT_EQ((*page1)[0].segment_count, 2);
    EXPECT_EQ((*page1)[1].id, "lsn_3");
    const auto page3 = repo->list(2, 4);
    ASSERT_EQ(page3->size(), 1U);
    EXPECT_EQ((*page3)[0].id, "lsn_0");
    EXPECT_EQ(repo->list(0, 0).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(repo->list(201, 0).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(repo->list(10, -1).error().code, ErrorCode::InvalidArgument);
}

TEST(SqliteRepo, RemoveDeletesItsSegmentsToo) {
    auto repo = memory_repo();
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    ASSERT_TRUE(repo->add_segment("lsn_1", segment(0)));
    ASSERT_TRUE(repo->remove("lsn_1"));
    EXPECT_EQ(repo->get("lsn_1").error().code, ErrorCode::NotFound);
    // Re-creating the same id must not resurrect old segments (foreign-key cascade).
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    EXPECT_TRUE(repo->get("lsn_1")->segments.empty());
}

TEST(SqliteRepo, SqlInjectionStringsAreJustData) {
    auto repo = memory_repo();
    const std::string evil = "x'); DROP TABLE lessons;--";
    ASSERT_TRUE(repo->create({"lsn_1", "en", "school", ""}));
    ASSERT_TRUE(repo->set_title("lsn_1", evil));
    EXPECT_EQ(repo->get("lsn_1")->title, evil);
    EXPECT_EQ(repo->get(evil).error().code, ErrorCode::NotFound);
    EXPECT_TRUE(repo->list(10, 0).has_value());  // table still exists
}

TEST(SqliteRepo, FailInterruptedOnlyTouchesGeneratingLessons) {
    auto repo = memory_repo();
    ASSERT_TRUE(repo->create({"a", "en", "school", ""}));
    ASSERT_TRUE(repo->create({"b", "en", "school", ""}));
    ASSERT_TRUE(repo->create({"c", "en", "school", ""}));
    ASSERT_TRUE(repo->finish("b", LessonStatus::Completed, std::nullopt));
    const auto n = repo->fail_interrupted();
    ASSERT_TRUE(n.has_value());
    EXPECT_EQ(*n, 2);
    EXPECT_EQ(repo->get("a")->status, LessonStatus::Failed);
    EXPECT_EQ(repo->get("b")->status, LessonStatus::Completed);
    EXPECT_EQ(repo->get("c")->status, LessonStatus::Failed);
    EXPECT_FALSE(repo->get("a")->error_message.empty());
}

TEST(SqliteRepo, DataSurvivesClosingAndReopeningTheFile) {
    TempFile file("podclass_repo_persist.db");
    {
        auto repo = SqliteLessonRepository::open({file.path, {}});
        ASSERT_TRUE(repo.has_value());
        ASSERT_TRUE((*repo)->create({"lsn_1", "en", "school", ""}));
        ASSERT_TRUE((*repo)->add_segment("lsn_1", segment(0)));
        ASSERT_TRUE((*repo)->finish("lsn_1", LessonStatus::Completed, std::nullopt));
    }
    auto again = SqliteLessonRepository::open({file.path, {}});
    ASSERT_TRUE(again.has_value());
    const auto got = (*again)->get("lsn_1");
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->status, LessonStatus::Completed);
    EXPECT_EQ(got->segments.size(), 1U);
    EXPECT_EQ((*again)->schema_version(), SqliteLessonRepository::latest_schema_version());
}

TEST(SqliteRepo, RefusesADatabaseFromANewerVersion) {
    TempFile file("podclass_repo_newer.db");
    {
        SQLite::Database db(file.path.string(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.exec("PRAGMA user_version = 999");
    }
    const auto repo = SqliteLessonRepository::open({file.path, {}});
    ASSERT_FALSE(repo.has_value());
    EXPECT_EQ(repo.error().code, ErrorCode::InvalidArgument);
    EXPECT_NE(repo.error().message.find("newer"), std::string::npos);
}

TEST(SqliteRepo, ANonDatabaseFileGivesAnErrorNotACrash) {
    TempFile file("podclass_repo_garbage.db");
    {
        std::ofstream out(file.path, std::ios::binary);
        out << std::string(4096, 'x');
    }
    const auto repo = SqliteLessonRepository::open({file.path, {}});
    ASSERT_FALSE(repo.has_value());
    EXPECT_EQ(repo.error().code, ErrorCode::Internal);
}

TEST(SqliteRepo, StatusStringsRoundTrip) {
    for (const auto s : {LessonStatus::Generating, LessonStatus::Completed, LessonStatus::Failed,
                         LessonStatus::Cancelled}) {
        EXPECT_EQ(lesson_status_from_string(to_string(s)), s);
    }
    EXPECT_FALSE(lesson_status_from_string("bogus").has_value());
}
