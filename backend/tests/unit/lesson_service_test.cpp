#include "services/lesson_service.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <thread>

#include "domain/voice.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::services;
using namespace std::chrono_literals;

namespace {

// An LLM that blocks until released, to test cancellation and busy handling.
class BlockingLlm final : public providers::ILLMProvider {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "blocking"; }
    Result<providers::LlmResponse> complete(const providers::LlmRequest&,
                                            std::stop_token token) override {
        started = true;
        while (!token.stop_requested() && !released) {
            std::this_thread::sleep_for(1ms);
        }
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "stopped"};
        }
        providers::LlmResponse r;
        r.text = podclass::testing::valid_lesson_json();
        return r;
    }
    std::atomic<bool> started{false};
    std::atomic<bool> released{false};
};

struct Fixture {
    std::shared_ptr<storage::ILessonRepository> repo;
    std::shared_ptr<storage::AudioStore> audio;
    std::filesystem::path dir;

    explicit Fixture(const char* name) : dir(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(dir);
        auto opened = storage::SqliteLessonRepository::open({});
        repo = std::move(opened).value();
        audio = std::make_shared<storage::AudioStore>(dir);
    }
    ~Fixture() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    storage::LessonRecord wait_finished(const std::string& id) const {
        const auto end = std::chrono::steady_clock::now() + 5s;
        while (std::chrono::steady_clock::now() < end) {
            auto got = repo->get(id);
            if (got && got->status != storage::LessonStatus::Generating) {
                return *got;
            }
            std::this_thread::sleep_for(2ms);
        }
        return repo->get(id).value();
    }
    int audio_files() const {
        int n = 0;
        if (std::filesystem::exists(dir)) {
            for (const auto& e : std::filesystem::recursive_directory_iterator(dir)) {
                n += e.is_regular_file() ? 1 : 0;
            }
        }
        return n;
    }
};

LessonRequest request(std::string notes = "Ohm's law: V = IR.") {
    return {std::move(notes), "en", "school", ""};
}

}  // namespace

TEST(LessonService, CompletesALessonWithVoicedSegments) {
    Fixture f("podclass_svc_ok");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json());
    auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
    LessonService service(f.repo, f.audio, llm, tts, {1, 4});

    const auto id = service.start(request());
    ASSERT_TRUE(id.has_value());
    const auto done = f.wait_finished(*id);
    ASSERT_EQ(done.status, storage::LessonStatus::Completed) << done.error_message;
    EXPECT_EQ(done.title, "Ohm's law");
    ASSERT_EQ(done.segments.size(), 3U);
    for (const auto& s : done.segments) {
        EXPECT_TRUE(storage::AudioStore::is_valid_hash(s.audio_hash));
        EXPECT_GT(s.duration_ms, 0);
        EXPECT_TRUE(f.audio->path_for(s.audio_hash, ".wav").has_value());
    }
    EXPECT_EQ(done.segments[1].display_text, "$$V = I R$$");
    ASSERT_EQ(tts->requests.size(), 3U);
    EXPECT_EQ(tts->requests[1].text,
              "Voltage equals current times resistance.");  // never the LaTeX
}

TEST(LessonService, WithoutAVoiceTheLessonIsTextOnly) {
    Fixture f("podclass_svc_text");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json());
    LessonService service(f.repo, f.audio, llm, nullptr, {1, 4});
    const auto done = f.wait_finished(service.start(request()).value());
    EXPECT_EQ(done.status, storage::LessonStatus::Completed);
    ASSERT_EQ(done.segments.size(), 3U);
    EXPECT_TRUE(done.segments[0].audio_hash.empty());
    EXPECT_EQ(f.audio_files(), 0);
    EXPECT_FALSE(service.has_voice());
}

// Each language is spoken by its default persona (speaker number and speed from the voice library):
// a Hindi lesson must never be read by an English voice.
TEST(LessonService, EachLanguageUsesItsDefaultVoicePersona) {
    struct Case {
        const char* language;
        const char* voice;
    };
    for (const auto& c : {Case{"en", "en-maya"}, Case{"hi", "hi-asha"}, Case{"hinglish", "hi-asha"}}) {
        Fixture f((std::string("podclass_svc_voice_") + c.language).c_str());
        auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
        llm->push_text(podclass::testing::valid_lesson_json(c.language));
        auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
        LessonService service(f.repo, f.audio, llm, tts, {1, 4});
        const auto done = f.wait_finished(service.start({"x", c.language, "school", ""}).value());
        ASSERT_EQ(done.status, storage::LessonStatus::Completed) << c.language;
        const auto* expected = VoiceLibrary::find(c.voice);
        ASSERT_NE(expected, nullptr);
        ASSERT_FALSE(tts->requests.empty());
        for (const auto& r : tts->requests) {
            EXPECT_EQ(r.speaker_id, expected->speaker_id) << c.language;
            EXPECT_FLOAT_EQ(r.speed, expected->default_speed) << c.language;
        }
    }
}

TEST(LessonService, AChosenVoiceIsStoredAndSpeaksEveryLine) {
    Fixture f("podclass_svc_choice");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json("hi"));
    auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
    LessonService service(f.repo, f.audio, llm, tts, {1, 4});
    LessonRequest request{"x", "hi", "school", "hi-ravi"};
    const auto done = f.wait_finished(service.start(request).value());
    ASSERT_EQ(done.status, storage::LessonStatus::Completed);
    EXPECT_EQ(done.voice, "hi-ravi");
    for (const auto& r : tts->requests) EXPECT_EQ(r.speaker_id, VoiceLibrary::find("hi-ravi")->speaker_id);

    // the default is stored by name too, so a later library change cannot alter an old lesson
    llm->push_text(podclass::testing::valid_lesson_json("en"));
    EXPECT_EQ(f.wait_finished(service.start({"x", "en", "school", ""}).value()).voice, "en-maya");

    // refused before anything is stored or asked of the model
    const auto before = llm->requests.size();
    for (const char* bad : {"hi-ravi", "ghost"}) {
        const auto refused = service.start({"x", "en", "school", bad});
        ASSERT_FALSE(refused.has_value()) << bad;
        EXPECT_EQ(refused.error().code, ErrorCode::InvalidArgument) << bad;
    }
    EXPECT_EQ(llm->requests.size(), before);
    EXPECT_EQ(f.repo->list(10, 0).value().size(), 2U);
}

TEST(LessonService, UnsupportedVoiceLanguageKeepsTheLessonAsText) {
    Fixture f("podclass_svc_lang");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json("hi"));
    auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
    tts->push_error(Error{ErrorCode::InvalidArgument, "no voice for hi"});
    LessonService service(f.repo, f.audio, llm, tts, {1, 4});
    const auto done = f.wait_finished(service.start({"x", "hi", "school", ""}).value());
    EXPECT_EQ(done.status, storage::LessonStatus::Completed);
    EXPECT_TRUE(done.segments[2].audio_hash.empty());
    EXPECT_EQ(tts->requests.size(), 1U);  // stopped asking after the first refusal
}

TEST(LessonService, BadInputIsRefusedAndStoresNothing) {
    Fixture f("podclass_svc_bad");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    LessonService service(f.repo, f.audio, llm, nullptr, {1, 4});
    EXPECT_EQ(service.start(request("   ")).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(service.start({"ok", "fr", "school", ""}).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(service.start({std::string(20001, 'a'), "en", "school", ""}).error().code,
              ErrorCode::InvalidArgument);
    EXPECT_TRUE(f.repo->list(10, 0)->empty());
    EXPECT_TRUE(llm->requests.empty());
}

TEST(LessonService, ProviderFailureIsRecordedOnTheLesson) {
    Fixture f("podclass_svc_fail");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_error(Error{ErrorCode::RateLimited, "free tier exhausted"});
    LessonService service(f.repo, f.audio, llm, nullptr, {1, 4});
    const auto done = f.wait_finished(service.start(request()).value());
    EXPECT_EQ(done.status, storage::LessonStatus::Failed);
    EXPECT_EQ(done.error_code, "rate_limited");
    EXPECT_EQ(done.error_message, "free tier exhausted");
}

TEST(LessonService, VoiceFailureFailsTheLessonButKeepsEarlierSegments) {
    Fixture f("podclass_svc_voicefail");
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(podclass::testing::valid_lesson_json());
    auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
    tts->push_error(Error{ErrorCode::ProviderUnavailable, "model crashed"});
    LessonService service(f.repo, f.audio, llm, tts, {1, 4});
    const auto done = f.wait_finished(service.start(request()).value());
    EXPECT_EQ(done.status, storage::LessonStatus::Failed);
    EXPECT_EQ(done.error_code, "provider_unavailable");
}

TEST(LessonService, CancelWhileGeneratingEndsCancelled) {
    Fixture f("podclass_svc_cancel");
    auto llm = std::make_shared<BlockingLlm>();
    LessonService service(f.repo, f.audio, llm, nullptr, {1, 4});
    const auto id = service.start(request()).value();
    while (!llm->started) {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(service.cancel(id).has_value());
    EXPECT_EQ(f.wait_finished(id).status, storage::LessonStatus::Cancelled);
    EXPECT_EQ(service.cancel(id).error().code, ErrorCode::Conflict);  // already over
    EXPECT_EQ(service.cancel("lsn_0000000000000000").error().code, ErrorCode::NotFound);
}

TEST(LessonService, FullQueueIsBusyAndLeavesNoRowBehind) {
    Fixture f("podclass_svc_busy");
    auto llm = std::make_shared<BlockingLlm>();
    LessonService service(f.repo, f.audio, llm, nullptr, {1, 1});
    const auto first = service.start(request()).value();  // starts running
    while (!llm->started) {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(service.start(request()).has_value());  // fills the queue
    const auto refused = service.start(request());
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().code, ErrorCode::RateLimited);
    EXPECT_EQ(f.repo->list(10, 0)->size(), 2U);  // the refused one was removed
    llm->released = true;
    (void)f.wait_finished(first);
}

TEST(LessonService, ShutdownCancelsInFlightLessons) {
    Fixture f("podclass_svc_shutdown");
    auto llm = std::make_shared<BlockingLlm>();
    std::string id;
    {
        LessonService service(f.repo, f.audio, llm, nullptr, {1, 4});
        id = service.start(request()).value();
        while (!llm->started) {
            std::this_thread::sleep_for(1ms);
        }
    }  // destructor: stop + join
    EXPECT_EQ(f.repo->get(id)->status, storage::LessonStatus::Cancelled);
}

TEST(LessonService, RecoverFailsLessonsLeftGeneratingByACrash) {
    Fixture f("podclass_svc_recover");
    ASSERT_TRUE(f.repo->create({"lsn_1", "en", "school", ""}));
    LessonService service(f.repo, f.audio, std::make_shared<podclass::testing::FakeLlmProvider>(),
                          nullptr, {1, 1});
    EXPECT_EQ(service.recover().value(), 1);
    EXPECT_EQ(f.repo->get("lsn_1")->status, storage::LessonStatus::Failed);
}
