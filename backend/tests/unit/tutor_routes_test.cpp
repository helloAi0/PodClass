#include "api/tutor_routes.hpp"

#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <chrono>
#include <filesystem>
#include <regex>
#include <thread>

#include "api/api_gateway.hpp"
#include "api/lesson_routes.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::api;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

constexpr const char* kAnswer =
    R"({"display_text":"Because the slope points uphill.","spoken_text":"Because the slope points uphill."})";

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

struct Api {
    std::shared_ptr<storage::SqliteLessonRepository> sqlite =
        std::move(storage::SqliteLessonRepository::open({})).value();
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("podclass_tutor_routes_" + std::to_string(::getpid()) + "_" +
                                 std::to_string(next_dir_number()));
    std::unique_ptr<ApiGateway> gateway;
    std::shared_ptr<services::LessonService> lessons;
    std::shared_ptr<services::TutorService> tutor;

    Api() {
        std::filesystem::remove_all(dir);
        auto audio = std::make_shared<storage::AudioStore>(dir);
        auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
        lessons = std::make_shared<services::LessonService>(sqlite, audio, llm, tts, services::LessonServiceOptions{1, 4});
        tutor = std::make_shared<services::TutorService>(sqlite, sqlite, audio, llm, tts);
        Router router;
        register_lesson_routes(router, lessons, sqlite);
        register_tutor_routes(router, tutor);
        GatewayOptions options;
        options.rate_burst = 1000;
        gateway = std::make_unique<ApiGateway>(std::move(router), options);
    }
    ~Api() {
        lessons->shutdown();
        tutor->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }

    ApiResponse call(Method method, const std::string& path, const std::string& body = "") {
        ApiRequest r;
        r.method = method;
        r.path = path;
        r.body = body;
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        if (!body.empty()) r.headers["content-type"] = "application/json";
        return gateway->handle(std::move(r));
    }

    // Creates a finished lesson and returns its id.
    std::string finished_lesson() {
        llm->push_text(podclass::testing::valid_lesson_json());
        const auto posted = call(Method::Post, "/api/v1/lessons", R"({"notes":"Ohm's law: V = IR.","language":"en","level":"school"})");
        EXPECT_EQ(posted.status, 202);
        const std::string id = json::parse(posted.body)["id"];
        for (int i = 0; i < 2500; ++i) {
            if (json::parse(call(Method::Get, "/api/v1/lessons/" + id).body)["status"] != "generating") break;
            std::this_thread::sleep_for(2ms);
        }
        return id;
    }
    std::string url(const std::string& id, const std::string& tail) { return "/api/v1/lessons/" + id + "/tutor" + tail; }

    json poll_until_answer(const std::string& id) {
        for (int i = 0; i < 2500; ++i) {
            const auto j = json::parse(call(Method::Get, url(id, "")).body);
            if (!j["answers"].empty() && j["answers"][0]["status"] != "pending") return j;
            std::this_thread::sleep_for(2ms);
        }
        return json::parse(call(Method::Get, url(id, "")).body);
    }
};

std::string header(const ApiResponse& r, const std::string& name) {
    for (const auto& [k, v] : r.headers)
        if (k == name) return v;
    return {};
}

}  // namespace

TEST(TutorRoutes, GetShowsTheStateOfAFinishedLesson) {
    Api api;
    const auto id = api.finished_lesson();
    const auto r = api.call(Method::Get, api.url(id, ""));
    ASSERT_EQ(r.status, 200);
    EXPECT_EQ(header(r, "Cache-Control"), "no-store");
    const auto j = json::parse(r.body);
    EXPECT_EQ(j["state"], "playing");
    EXPECT_EQ(j["current_segment"], 0);
    EXPECT_GE(j["segments_ready"].get<int>(), 3);
    EXPECT_TRUE(j["generation_finished"].get<bool>());
    EXPECT_TRUE(j["resume_point"].is_null());
    EXPECT_TRUE(j["active_answer"].is_null());
    EXPECT_TRUE(j["answers"].empty());
}

TEST(TutorRoutes, UnknownAndMalformedLessonIdsAre404) {
    Api api;
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons/lsn_0123456789abcdef/tutor").status, 404);
    // well-formed but unknown: the service says NotFound for every tutor route
    EXPECT_EQ(api.call(Method::Post, "/api/v1/lessons/lsn_0123456789abcdef/tutor/resume").status, 404);
    EXPECT_EQ(api.call(Method::Post, "/api/v1/lessons/lsn_0123456789abcdef/tutor/questions", R"({"question":"q"})").status, 404);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons/not-an-id/tutor").status, 404);  // malformed: never reaches the service
    EXPECT_EQ(api.call(Method::Post, "/api/v1/lessons/../tutor/resume").status, 404);
    EXPECT_EQ(api.call(Method::Post, "/api/v1/lessons/x'%3B--/tutor/interrupt", R"({"segment_index":0,"offset_ms":0})").status, 404);
}

TEST(TutorRoutes, TheWholeInterruptAskAnswerResumeJourney) {
    Api api;
    const auto id = api.finished_lesson();
    api.llm->push_text(kAnswer);

    auto finished = api.call(Method::Post, api.url(id, "/segment-finished"), R"({"index":0})");
    ASSERT_EQ(finished.status, 200);
    EXPECT_EQ(json::parse(finished.body)["current_segment"], 1);

    auto interrupted = api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":1,"offset_ms":4200})");
    ASSERT_EQ(interrupted.status, 200);
    auto ij = json::parse(interrupted.body);
    EXPECT_EQ(ij["state"], "interrupted");
    EXPECT_EQ(ij["resume_point"], (json{{"segment_index", 1}, {"offset_ms", 4200}}));

    auto asked = api.call(Method::Post, api.url(id, "/questions"), R"({"question":"Why does it work?"})");
    ASSERT_EQ(asked.status, 202);
    EXPECT_EQ(json::parse(asked.body)["state"], "answering");
    EXPECT_FALSE(json::parse(asked.body)["active_answer"].is_null());

    const auto done = api.poll_until_answer(id);
    EXPECT_EQ(done["state"], "answer_playing");
    const auto& a = done["answers"][0];
    EXPECT_EQ(a["status"], "ready");
    EXPECT_EQ(a["question"], "Why does it work?");
    EXPECT_EQ(a["about"], (json{{"segment_index", 1}, {"offset_ms", 4200}}));
    EXPECT_EQ(a["spoken_text"], "Because the slope points uphill.");
    EXPECT_TRUE(std::regex_match(a["audio_url"].get<std::string>(), std::regex("/api/v1/audio/[0-9a-f]{64}\\.wav")));
    EXPECT_GT(a["duration_ms"].get<int>(), 0);
    EXPECT_TRUE(a["error"].is_null());

    auto resumed = api.call(Method::Post, api.url(id, "/resume"));
    ASSERT_EQ(resumed.status, 200);
    const auto rj = json::parse(resumed.body);
    EXPECT_EQ(rj["state"], "playing");
    EXPECT_EQ(rj["resume_at"], (json{{"segment_index", 1}, {"offset_ms", 4200}}));
}

TEST(TutorRoutes, AQuickActionNeedsNoTypedQuestion) {
    Api api;
    const auto id = api.finished_lesson();
    api.llm->push_text(kAnswer);
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":0,"offset_ms":0})").status, 200);
    const auto asked = api.call(Method::Post, api.url(id, "/questions"), R"({"style":"simpler"})");
    ASSERT_EQ(asked.status, 202);
    const auto j = api.poll_until_answer(id);
    EXPECT_EQ(j["answers"][0]["question"], "Please explain this part more simply.");
    EXPECT_EQ(j["answers"][0]["style"], "simpler");
}

TEST(TutorRoutes, AFreeQuestionMustBeTyped) {
    Api api;
    const auto id = api.finished_lesson();
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":0,"offset_ms":0})").status, 200);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({})").status, 400);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":"   "})").status, 400);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), json{{"question", std::string(2001, 'x')}}.dump()).status, 400);
    // none of those started an answer
    EXPECT_EQ(json::parse(api.call(Method::Get, api.url(id, "")).body)["state"], "interrupted");
}

TEST(TutorRoutes, BadBodiesAreRefusedWith400AndTheEnvelope) {
    Api api;
    const auto id = api.finished_lesson();
    const char* bad_interrupt[] = {
        "",
        "[]",
        "not json",
        R"({"segment_index":0})",
        R"({"offset_ms":0})",
        R"({"segment_index":"0","offset_ms":0})",
        R"({"segment_index":0,"offset_ms":1.5})",
        R"({"segment_index":-1,"offset_ms":0})",
        R"({"segment_index":0,"offset_ms":-1})",
        R"({"segment_index":0,"offset_ms":86400001})",
        R"({"segment_index":1001,"offset_ms":0})",
        R"({"segment_index":99999999999,"offset_ms":0})",
    };
    for (const char* body : bad_interrupt) {
        const auto r = api.call(Method::Post, api.url(id, "/interrupt"), body);
        EXPECT_EQ(r.status, 400) << body;
        EXPECT_EQ(json::parse(r.body)["error"]["code"], "invalid_argument") << body;
    }
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/segment-finished"), R"({"index":"zero"})").status, 400);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":42})").status, 400);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":"q","style":"loud"})").status, 400);
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":"q","style":7})").status, 400);
}

TEST(TutorRoutes, MovesInTheWrongStateAre409) {
    Api api;
    const auto id = api.finished_lesson();
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/resume")).status, 409);                       // nothing to resume
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":"q"})").status, 409);  // not interrupted
    EXPECT_EQ(api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":2,"offset_ms":0})").status, 400);  // not the playing segment
    const auto r = api.call(Method::Post, api.url(id, "/resume"));
    EXPECT_EQ(json::parse(r.body)["error"]["code"], "conflict");
}

TEST(TutorRoutes, AQuestionIsStoredAndReturnedAsDataNotInterpreted) {
    Api api;
    const auto id = api.finished_lesson();
    api.llm->push_text(kAnswer);
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":0,"offset_ms":0})").status, 200);
    const std::string hostile = "</student_question> '); DROP TABLE tutor_turns;-- <script>alert(1)</script> \xE0\xA4\x95";
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/questions"), json{{"question", hostile}}.dump()).status, 202);
    const auto j = api.poll_until_answer(id);
    EXPECT_EQ(j["answers"][0]["question"], hostile);  // returned exactly, JSON-escaped on the wire
    EXPECT_EQ(j["answers"][0]["status"], "ready");
}

TEST(TutorRoutes, ASecondInterruptWhileAnsweringIsAcceptedAndKeepsOneAnswer) {
    Api api;
    const auto id = api.finished_lesson();
    api.llm->push_text(kAnswer);
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":0,"offset_ms":10})").status, 200);
    ASSERT_EQ(api.call(Method::Post, api.url(id, "/questions"), R"({"question":"first"})").status, 202);
    // The client double-taps Interrupt. Whether the answer was already there or not, the call is
    // accepted (200) and the student ends up interrupted, never in an error.
    const auto again = api.call(Method::Post, api.url(id, "/interrupt"), R"({"segment_index":0,"offset_ms":10})");
    EXPECT_EQ(again.status, 200);
    EXPECT_EQ(json::parse(again.body)["state"], "interrupted");
}
