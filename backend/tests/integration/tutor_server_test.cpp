// Real sockets: interrupt, ask, hear the answer, resume - through the HTTP server, as a browser would.
#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif
#include <httplib.h>

#include <chrono>
#include <filesystem>
#include <thread>

#include "api/api_gateway.hpp"
#include "api/audio_routes.hpp"
#include "api/lesson_routes.hpp"
#include "api/tutor_routes.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "transport/http_server.hpp"

using namespace podclass;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

struct Stack {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("podclass_tutor_it_" + std::to_string(::getpid()) + "_" +
                                 std::to_string(next_dir_number()));
    std::shared_ptr<storage::SqliteLessonRepository> repo;
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    std::shared_ptr<services::LessonService> lessons;
    std::shared_ptr<services::TutorService> tutor;
    std::unique_ptr<transport::HttpServer> server;
    int port = 0;

    Stack() {
        std::filesystem::remove_all(dir);
        repo = std::move(storage::SqliteLessonRepository::open({})).value();
        auto audio = std::make_shared<storage::AudioStore>(dir);
        auto tts = std::make_shared<podclass::testing::FakeTtsEngine>();
        lessons = std::make_shared<services::LessonService>(repo, audio, llm, tts, services::LessonServiceOptions{1, 4});
        tutor = std::make_shared<services::TutorService>(repo, repo, audio, llm, tts);
        api::Router router;
        api::register_lesson_routes(router, lessons, repo);
        api::register_tutor_routes(router, tutor);
        api::register_audio_routes(router, audio);
        auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
        transport::HttpServerOptions options;
        options.port = 0;
        server = std::make_unique<transport::HttpServer>(gateway, options);
        port = server->start().value_or(0);
    }
    ~Stack() {
        server->stop();
        lessons->shutdown();
        tutor->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

}  // namespace

TEST(TutorServer, ABrowserCanInterruptAskHearTheAnswerAndResume) {
    Stack s;
    ASSERT_GT(s.port, 0);
    s.llm->push_text(podclass::testing::valid_lesson_json());
    s.llm->push_text(R"({"display_text":"Because the slope points uphill.","spoken_text":"Because the slope points uphill."})");
    httplib::Client c("127.0.0.1", s.port);
    c.set_read_timeout(10);

    const auto created = c.Post("/api/v1/lessons", R"({"notes":"Explain Ohm's law in simple words.","level":"school"})", "application/json");
    ASSERT_TRUE(created);
    const auto id = json::parse(created->body)["id"].get<std::string>();
    const std::string tutor = "/api/v1/lessons/" + id + "/tutor";
    for (int i = 0; i < 2500; ++i) {  // wait for the lesson
        const auto r = c.Get("/api/v1/lessons/" + id);
        if (r && json::parse(r->body)["status"] != "generating") break;
        std::this_thread::sleep_for(2ms);
    }

    const auto state = c.Get(tutor);
    ASSERT_TRUE(state);
    ASSERT_EQ(state->status, 200);
    EXPECT_EQ(state->get_header_value("Cache-Control"), "no-store");
    EXPECT_EQ(json::parse(state->body)["state"], "playing");

    const auto interrupted = c.Post(tutor + "/interrupt", R"({"segment_index":0,"offset_ms":1234})", "application/json");
    ASSERT_TRUE(interrupted);
    EXPECT_EQ(interrupted->status, 200);
    const auto asked = c.Post(tutor + "/questions", R"({"question":"Why?"})", "application/json");
    ASSERT_TRUE(asked);
    EXPECT_EQ(asked->status, 202);

    json answer;
    for (int i = 0; i < 2500; ++i) {  // poll for the answer, like the web app does
        const auto r = c.Get(tutor);
        ASSERT_TRUE(r);
        const auto j = json::parse(r->body);
        if (!j["answers"].empty() && j["answers"][0]["status"] != "pending") {
            answer = j["answers"][0];
            break;
        }
        std::this_thread::sleep_for(2ms);
    }
    ASSERT_EQ(answer["status"], "ready");

    // The answer's audio is a normal audio file: whole, and by byte range.
    const auto url = answer["audio_url"].get<std::string>();
    const auto whole = c.Get(url);
    ASSERT_TRUE(whole);
    EXPECT_EQ(whole->status, 200);
    EXPECT_EQ(whole->body.substr(0, 4), "RIFF");
    const httplib::Headers range_header{{"Range", "bytes=0-99"}};
    const auto part = c.Get(url, range_header);
    ASSERT_TRUE(part);
    EXPECT_EQ(part->status, 206);
    EXPECT_EQ(part->body.size(), 100U);

    const auto resumed = c.Post(tutor + "/resume", "", "application/json");
    ASSERT_TRUE(resumed);
    ASSERT_EQ(resumed->status, 200);
    EXPECT_EQ(json::parse(resumed->body)["resume_at"], (json{{"segment_index", 0}, {"offset_ms", 1234}}));
}

TEST(TutorServer, RefusalsTravelAsTheStandardEnvelope) {
    Stack s;
    ASSERT_GT(s.port, 0);
    httplib::Client c("127.0.0.1", s.port);
    const auto missing = c.Get("/api/v1/lessons/lsn_0123456789abcdef/tutor");
    ASSERT_TRUE(missing);
    EXPECT_EQ(missing->status, 404);
    EXPECT_EQ(json::parse(missing->body)["error"]["code"], "not_found");
    const auto bad = c.Post("/api/v1/lessons/lsn_0123456789abcdef/tutor/interrupt", "{", "application/json");
    ASSERT_TRUE(bad);
    EXPECT_EQ(bad->status, 400);
}
