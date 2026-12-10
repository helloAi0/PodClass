#include "services/lesson_events.hpp"

#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <atomic>
#include <filesystem>
#include <thread>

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
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school", ""});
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
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school", ""});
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
    const auto id = rig.service->start({"Explain Ohm's law in simple words.", "en", "school", ""});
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

namespace {

// Voices the first segment at once, then blocks on the second until it is stopped.
class StallingTts final : public providers::ITTSEngine {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "stalling"; }
    Result<audio::AudioClip> synthesize(const providers::TtsRequest& request,
                                        std::stop_token token) override {
        const int call = ++calls;
        if (call >= 2) {
            second_started = true;
            while (!token.stop_requested()) {
                std::this_thread::sleep_for(1ms);
            }
            return Error{ErrorCode::Cancelled, "stopped"};
        }
        return inner.synthesize(request, token);
    }
    podclass::testing::FakeTtsEngine inner;
    std::atomic<int> calls{0};
    std::atomic<bool> second_started{false};
};

}  // namespace

// PROJECT_PLAN Phase 3: "Cancel stops the job: no further events and no further
// provider calls (verified with a mock call counter)" and progressive delivery.
TEST(LessonEvents, TheFirstSegmentIsPublishedBeforeTheLessonIsFinishedAndCancelStopsEverything) {
    const auto dir = std::filesystem::temp_directory_path() / "podclass_events_cancel";
    std::filesystem::remove_all(dir);
    std::shared_ptr<storage::ILessonRepository> repo =
        std::move(storage::SqliteLessonRepository::open({})).value();
    auto hub = std::make_shared<EventHub>();
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json());
    auto tts = std::make_shared<StallingTts>();
    LessonService service(repo, std::make_shared<storage::AudioStore>(dir), llm, tts,
                          LessonServiceOptions{1, 4}, hub);
    const auto id = service.start({"Explain Ohm's law in simple words.", "en", "school", ""});
    ASSERT_TRUE(id);

    // Wait until the 2nd segment is being voiced: the 1st must already be visible.
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (!tts->second_started && std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(tts->second_started);
    const auto early = hub->wait_after(*id, 0, 10ms, {});
    ASSERT_TRUE(early.known);
    EXPECT_FALSE(early.closed);  // the lesson is NOT finished...
    int segments_early = 0;
    for (const auto& e : early.events) {
        segments_early += e.type == "segment.ready" ? 1 : 0;
    }
    EXPECT_EQ(segments_early, 1);  // ...but segment 0 already arrived

    ASSERT_TRUE(service.cancel(*id));
    const auto events = collect(*hub, *id);
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.back().type, "lesson.cancelled");
    int segments = 0;
    for (const auto& e : events) {
        segments += e.type == "segment.ready" ? 1 : 0;
    }
    EXPECT_EQ(segments, 1);               // no further segments
    EXPECT_EQ(tts->calls.load(), 2);      // no further TTS calls
    EXPECT_EQ(llm->requests.size(), 1U);  // no further LLM calls
    service.shutdown();
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}
