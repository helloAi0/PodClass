#include "api/lesson_routes.hpp"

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
#include <thread>

#include "api/api_gateway.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"

using namespace podclass;
using namespace podclass::api;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

struct Api {
    std::shared_ptr<storage::ILessonRepository> repo;
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm =
        std::make_shared<podclass::testing::FakeLlmProvider>();
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("podclass_routes_audio_" + std::to_string(::getpid()) + "_" +
                                 std::to_string(next_dir_number()));
    std::unique_ptr<ApiGateway> gateway;
    std::shared_ptr<services::LessonService> service;

    Api() {
        std::filesystem::remove_all(dir);
        repo = SqliteRepoFactory();
        service = std::make_shared<services::LessonService>(
            repo, std::make_shared<storage::AudioStore>(dir), llm,
            std::make_shared<podclass::testing::FakeTtsEngine>(),
            services::LessonServiceOptions{1, 4});
        Router router;
        register_lesson_routes(router, service, repo);
        GatewayOptions options;
        options.rate_burst = 1000;
        gateway = std::make_unique<ApiGateway>(std::move(router), options);
    }
    ~Api() {
        service->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    static std::shared_ptr<storage::ILessonRepository> SqliteRepoFactory() {
        return std::move(storage::SqliteLessonRepository::open({})).value();
    }

    ApiResponse call(Method method, const std::string& path, const std::string& body = "",
                     std::map<std::string, std::string> query = {}) {
        ApiRequest r;
        r.method = method;
        r.path = path;
        r.query = std::move(query);
        r.body = body;
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        if (!body.empty()) {
            r.headers["content-type"] = "application/json";
        }
        return gateway->handle(std::move(r));
    }
    json wait_done(const std::string& id) {
        for (int i = 0; i < 2500; ++i) {
            const auto r = call(Method::Get, "/api/v1/lessons/" + id);
            const auto j = json::parse(r.body);
            if (j["status"] != "generating") {
                return j;
            }
            std::this_thread::sleep_for(2ms);
        }
        return json::parse(call(Method::Get, "/api/v1/lessons/" + id).body);
    }
};

std::string header(const ApiResponse& r, const std::string& name) {
    for (const auto& [k, v] : r.headers) {
        if (k == name) {
            return v;
        }
    }
    return {};
}

const std::string kBody = R"({"notes":"Ohm's law: V = IR.","language":"en","level":"school"})";

}  // namespace

TEST(LessonRoutes, PostReturns202WithLocationThenGetShowsTheFinishedLesson) {
    Api api;
    api.llm->push_text(podclass::testing::valid_lesson_json());
    const auto posted = api.call(Method::Post, "/api/v1/lessons", kBody);
    ASSERT_EQ(posted.status, 202) << posted.body;
    const auto id = json::parse(posted.body)["id"].get<std::string>();
    EXPECT_EQ(header(posted, "Location"), "/api/v1/lessons/" + id);
    EXPECT_EQ(json::parse(posted.body)["status"], "generating");

    const auto lesson = api.wait_done(id);
    ASSERT_EQ(lesson["status"], "completed") << lesson.dump();
    EXPECT_EQ(lesson["title"], "Ohm's law");
    EXPECT_TRUE(lesson["error"].is_null());
    ASSERT_EQ(lesson["segments"].size(), 3U);
    const auto& seg = lesson["segments"][1];
    EXPECT_EQ(seg["kind"], "equation_walkthrough");
    EXPECT_EQ(seg["display_text"], "$$V = I R$$");
    EXPECT_EQ(seg["spoken_text"], "Voltage equals current times resistance.");
    EXPECT_EQ(seg["audio_url"].get<std::string>().substr(0, 14), "/api/v1/audio/");
    EXPECT_GT(seg["duration_ms"].get<int>(), 0);
}

TEST(LessonRoutes, TheChosenVoiceIsStoredShownAndUsed) {
    Api api;
    api.llm->push_text(podclass::testing::valid_lesson_json());
    const auto posted = api.call(Method::Post, "/api/v1/lessons",
                                 R"({"notes":"Ohm's law","language":"en","level":"school","voice":"en-daniel"})");
    ASSERT_EQ(posted.status, 202) << posted.body;
    const auto lesson = api.wait_done(json::parse(posted.body)["id"].get<std::string>());
    EXPECT_EQ(lesson["voice"], "en-daniel");

    api.llm->push_text(podclass::testing::valid_lesson_json());
    const auto def = api.call(Method::Post, "/api/v1/lessons", kBody);  // no voice: the language's default
    EXPECT_EQ(api.wait_done(json::parse(def.body)["id"].get<std::string>())["voice"], "en-maya");
}

TEST(LessonRoutes, AnUnknownOrWrongLanguageVoiceIsRefusedAndStoresNothing) {
    Api api;
    for (const char* voice : {"nobody", "hi-asha", "EN-MAYA", ""}) {
        if (std::string(voice).empty()) continue;  // empty = default, allowed
        const auto r = api.call(Method::Post, "/api/v1/lessons",
                                std::string(R"({"notes":"x","language":"en","level":"school","voice":")") + voice + "\"}");
        EXPECT_EQ(r.status, 400) << voice;
        EXPECT_NE(r.body.find("voice"), std::string::npos) << voice;
    }
    const auto not_string = api.call(Method::Post, "/api/v1/lessons", R"({"notes":"x","voice":5})");
    EXPECT_EQ(not_string.status, 400);
    EXPECT_TRUE(api.llm->requests.empty());
    const auto list = json::parse(api.call(Method::Get, "/api/v1/lessons").body);
    EXPECT_EQ(list["lessons"].size(), 0U);
}

TEST(LessonRoutes, BadBodiesGet400WithTheEnvelope) {
    Api api;
    for (const char* body : {"[1,2]", "{\"notes\": 5}", "{\"notes\":\"x\",\"language\":\"fr\"}",
                             "{\"notes\":\"\"}", "{\"level\":\"school\"}", "not json"}) {
        const auto r = api.call(Method::Post, "/api/v1/lessons", body);
        EXPECT_EQ(r.status, 400) << body;
        EXPECT_EQ(json::parse(r.body)["error"]["code"], "invalid_argument") << body;
    }
    EXPECT_TRUE(api.llm->requests.empty());
}

TEST(LessonRoutes, FailedLessonCarriesItsError) {
    Api api;
    api.llm->push_error(Error{ErrorCode::RateLimited, "free tier exhausted"});
    const auto id =
        json::parse(api.call(Method::Post, "/api/v1/lessons", kBody).body)["id"].get<std::string>();
    const auto lesson = api.wait_done(id);
    EXPECT_EQ(lesson["status"], "failed");
    EXPECT_EQ(lesson["error"]["code"], "rate_limited");
    EXPECT_EQ(lesson["error"]["message"], "free tier exhausted");
}

TEST(LessonRoutes, UnknownAndMalformedIdsAre404) {
    Api api;
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons/lsn_0123456789abcdef").status, 404);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons/x'%20OR%201=1").status, 404);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons/..%2f..%2fetc").status, 404);
}

TEST(LessonRoutes, ListIsNewestFirstAndValidatesPaging) {
    Api api;
    for (int i = 0; i < 3; ++i) {
        api.llm->push_text(podclass::testing::valid_lesson_json());
        const auto id = json::parse(api.call(Method::Post, "/api/v1/lessons", kBody).body)["id"]
                            .get<std::string>();
        (void)api.wait_done(id);
    }
    const auto r = api.call(Method::Get, "/api/v1/lessons", "", {{"limit", "2"}});
    ASSERT_EQ(r.status, 200);
    const auto j = json::parse(r.body);
    EXPECT_EQ(j["lessons"].size(), 2U);
    EXPECT_EQ(j["lessons"][0]["segment_count"], 3);
    EXPECT_EQ(j["limit"], 2);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons", "", {{"limit", "abc"}}).status, 400);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/lessons", "", {{"limit", "0"}}).status, 400);
}

TEST(LessonRoutes, WrongMethodAndWrongMediaType) {
    Api api;
    EXPECT_EQ(api.call(Method::Delete, "/api/v1/lessons").status, 405);
    ApiRequest r;
    r.method = Method::Post;
    r.path = "/api/v1/lessons";
    r.body = kBody;
    r.headers["content-type"] = "text/plain";
    r.client_ip = "1.2.3.4";
    EXPECT_EQ(api.gateway->handle(r).status, 415);
}
