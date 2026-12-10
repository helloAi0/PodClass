// Real sockets: the whole stack, with a server-sent event stream read by httplib::Client.
#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif
#include <httplib.h>

#include <filesystem>

#include "api/api_gateway.hpp"
#include "api/lesson_routes.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "transport/http_server.hpp"

using namespace podclass;
using namespace std::chrono_literals;

namespace {

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

struct Stack {
    std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("podclass_sse_it_" + std::to_string(::getpid()) + "_" + std::to_string(next_dir_number()));
    std::shared_ptr<storage::ILessonRepository> repo;
    std::shared_ptr<services::EventHub> hub = std::make_shared<services::EventHub>();
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm =
        std::make_shared<podclass::testing::FakeLlmProvider>();
    std::shared_ptr<services::LessonService> service;
    std::unique_ptr<transport::HttpServer> server;
    int port = 0;

    Stack() {
        std::filesystem::remove_all(dir);
        repo = std::move(storage::SqliteLessonRepository::open({})).value();
        service = std::make_shared<services::LessonService>(
            repo, std::make_shared<storage::AudioStore>(dir), llm,
            std::make_shared<podclass::testing::FakeTtsEngine>(),
            services::LessonServiceOptions{1, 4}, hub);
        api::Router router;
        api::register_lesson_routes(router, service, repo, hub);
        auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
        transport::HttpServerOptions options;
        options.port = 0;
        server = std::make_unique<transport::HttpServer>(gateway, options);
        port = server->start().value_or(0);
    }
    ~Stack() {
        server->stop();
        service->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

}  // namespace

TEST(SseServer, ABrowserStyleClientReceivesTheWholeLessonOverOneConnection) {
    Stack s;
    ASSERT_GT(s.port, 0);
    s.llm->push_text(podclass::testing::valid_lesson_json());
    httplib::Client c("127.0.0.1", s.port);
    c.set_read_timeout(10);
    const auto created = c.Post(
        "/api/v1/lessons", R"({"notes":"Explain Ohm's law in simple words.","level":"school"})",
        "application/json");
    ASSERT_TRUE(created);
    ASSERT_EQ(created->status, 202);
    const auto id = nlohmann::json::parse(created->body)["id"].get<std::string>();

    std::string stream;
    const auto res =
        c.Get("/api/v1/lessons/" + id + "/events", [&](const char* data, std::size_t len) {
            stream.append(data, len);
            return true;
        });
    ASSERT_TRUE(res);
    EXPECT_EQ(res->status, 200);
    EXPECT_EQ(res->get_header_value("Content-Type").substr(0, 17), "text/event-stream");
    EXPECT_NE(stream.find("event: lesson.title"), std::string::npos);
    EXPECT_NE(stream.find("id: 5\nevent: lesson.completed"), std::string::npos);
}

TEST(SseServer, StoppingTheServerEndsAnOpenStreamPromptly) {
    Stack s;
    ASSERT_GT(s.port, 0);
    // No scripted answer is needed: the fake fails the lesson at once, so use a
    // lesson id that exists and is "generating" in the repo only (never run).
    ASSERT_TRUE(s.repo->create({"lsn_aaaaaaaaaaaaaaaa", "en", "school", ""}));
    s.hub->open("lsn_aaaaaaaaaaaaaaaa");

    std::atomic<bool> ended{false};
    std::jthread reader([&] {
        httplib::Client c("127.0.0.1", s.port);
        c.set_read_timeout(20);
        (void)c.Get("/api/v1/lessons/lsn_aaaaaaaaaaaaaaaa/events",
                    [](const char*, std::size_t) { return true; });
        ended = true;
    });
    std::this_thread::sleep_for(200ms);
    EXPECT_FALSE(ended);  // held open, waiting
    const auto start = std::chrono::steady_clock::now();
    s.server->stop();
    reader.join();
    EXPECT_LT(std::chrono::steady_clock::now() - start, 5s);
    EXPECT_TRUE(ended);
}
