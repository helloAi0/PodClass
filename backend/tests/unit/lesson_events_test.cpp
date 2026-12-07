#include "services/lesson_events.hpp"

#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <filesystem>

#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "services/lesson_service.hpp"
#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::services;
using namespace std::chrono_literals;

namespace {

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

// Collects the whole live stream of a lesson.
std::vector<LessonEvent> collect(EventHub& hub, const std::string& id) {
    std::vector<LessonEvent> all;
    int last = 0;
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < end) {
        const auto batch = hub.wait_after(id, last, 100ms, {});
        for (const auto& e : batch.events) {
            all.push_back(e);
            last = e.id;
        }
        if (batch.closed && (batch.events.empty() || batch.events.back().terminal)) {
            break;
        }
    }
    return all;
}

struct Rig {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("podclass_events_audio_" + std::to_string(::getpid()) + "_" +
                                 std::to_string(next_dir_number()));
    std::shared_ptr<storage::ILessonRepository> repo;
    std::shared_ptr<EventHub> hub = std::make_shared<EventHub>();
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm =
        std::make_shared<podclass::testing::FakeLlmProvider>();
    std::unique_ptr<LessonService> service;
    Rig() {
        std::filesystem::remove_all(dir);
        repo = std::move(storage::SqliteLessonRepository::open({})).value();
        service = std::make_unique<LessonService>(
            repo, std::make_shared<storage::AudioStore>(dir), llm,
            std::make_shared<podclass::testing::FakeTtsEngine>(), LessonServiceOptions{1, 4}, hub);
    }
    ~Rig() {
        service->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

}  // namespace

TEST(LessonEvents, ALiveLessonPublishesTitleSegmentsAndCompletion) {
    Rig rig;
    rig.llm->push_text(podclass::testing::valid_lesson_json());
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school"});
    ASSERT_TRUE(id);
    const auto events = collect(*rig.hub, *id);
    ASSERT_EQ(events.size(), 5U);  // title + 3 segments + completed
    EXPECT_EQ(events[0].type, "lesson.title");
    EXPECT_EQ(events[1].type, "segment.ready");
    EXPECT_EQ(events[3].type, "segment.ready");
    EXPECT_EQ(events[4].type, "lesson.completed");
    for (std::size_t i = 0; i < events.size(); ++i) {
        EXPECT_EQ(events[i].id, static_cast<int>(i) + 1);
    }
    const auto segment = nlohmann::json::parse(events[1].data);
    EXPECT_EQ(segment["index"], 0);
    EXPECT_TRUE(segment["audio_url"].is_string());
}

TEST(LessonEvents, ReplayFromTheDatabaseMatchesTheLiveStreamExactly) {
    Rig rig;
    rig.llm->push_text(podclass::testing::valid_lesson_json());
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school"});
    ASSERT_TRUE(id);
    const auto live = collect(*rig.hub, *id);
    const auto replay = replay_events(rig.repo->get(*id).value());
    ASSERT_EQ(live.size(), replay.size());
    for (std::size_t i = 0; i < live.size(); ++i) {
        EXPECT_EQ(live[i].id, replay[i].id);
        EXPECT_EQ(live[i].type, replay[i].type);
        EXPECT_EQ(live[i].data, replay[i].data);
    }
}

TEST(LessonEvents, AFailedLessonEndsWithLessonFailed) {
    Rig rig;
    rig.llm->push_error(Error{ErrorCode::ProviderUnavailable, "down"});
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school"});
    ASSERT_TRUE(id);
    const auto events = collect(*rig.hub, *id);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].type, "lesson.failed");
    EXPECT_TRUE(events[0].terminal);
    const auto data = nlohmann::json::parse(events[0].data);
    EXPECT_EQ(data["error"]["code"], "provider_unavailable");
    const auto replay = replay_events(rig.repo->get(*id).value());
    ASSERT_EQ(replay.size(), 1U);
    EXPECT_EQ(replay[0].data, events[0].data);
}

TEST(LessonEvents, AGeneratingLessonReplaysWithoutATerminalEvent) {
    storage::LessonRecord r;
    r.status = storage::LessonStatus::Generating;
    r.title = "T";
    const auto events = replay_events(r);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_FALSE(events[0].terminal);
}
