// "Restart" the whole backend on the same data directory and prove that nothing is lost:
// lessons, segments, the audio bytes, the SSE history, and crash recovery.
#include <gtest/gtest.h>
#include <httplib.h>

#include <atomic>
#include <filesystem>

#include "api/api_gateway.hpp"
#include "api/audio_routes.hpp"
#include "api/lesson_routes.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "fakes/sample_lesson.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "transport/http_server.hpp"

using namespace podclass;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

// One "run" of the server over a data directory. Destroying it is the shutdown.
class BackendRun {
public:
    BackendRun(const std::filesystem::path& data,
               std::shared_ptr<podclass::testing::FakeLlmProvider> llm) {
        std::filesystem::create_directories(data);
        repo_ =
            std::move(storage::SqliteLessonRepository::open({data / "podclass.db", {}})).value();
        auto audio = std::make_shared<storage::AudioStore>(data / "audio");
        hub_ = std::make_shared<services::EventHub>();
        service_ = std::make_shared<services::LessonService>(
            repo_, audio, std::move(llm), std::make_shared<podclass::testing::FakeTtsEngine>(),
            services::LessonServiceOptions{1, 4}, hub_);
        recovered_ = service_->recover().value_or(-1);
        api::Router router;
        api::register_lesson_routes(router, service_, repo_, hub_);
        api::register_audio_routes(router, audio);
        auto gateway = std::make_shared<api::ApiGateway>(std::move(router), api::GatewayOptions{});
        transport::HttpServerOptions options;
        options.port = 0;
        server_ = std::make_unique<transport::HttpServer>(gateway, options);
        port_ = server_->start().value_or(0);
    }
    ~BackendRun() {
        server_->stop();
        service_->shutdown();
    }
    [[nodiscard]] httplib::Client client() const {
        httplib::Client c("127.0.0.1", port_);
        c.set_read_timeout(10);
        return c;
    }
    [[nodiscard]] int recovered() const { return recovered_; }
    [[nodiscard]] storage::ILessonRepository& repo() { return *repo_; }

private:
    std::shared_ptr<storage::ILessonRepository> repo_;
    std::shared_ptr<services::EventHub> hub_;
    std::shared_ptr<services::LessonService> service_;
    std::unique_ptr<transport::HttpServer> server_;
    int port_ = 0;
    int recovered_ = 0;
};

std::filesystem::path fresh_dir() {
    static std::atomic<int> n{0};
    auto dir =
        std::filesystem::temp_directory_path() /
        ("podclass_persist_" +
         std::to_string(std::filesystem::file_time_type::clock::now().time_since_epoch().count()) +
         "_" + std::to_string(n++));
    std::filesystem::remove_all(dir);
    return dir;
}

std::string read_stream(httplib::Client& c, const std::string& path) {
    std::string out;
    const auto res = c.Get(path, [&](const char* d, std::size_t n) {
        out.append(d, n);
        return true;
    });
    EXPECT_TRUE(res);
    return out;
}

}  // namespace

TEST(Persistence, ALessonItsAudioAndItsEventHistorySurviveARestart) {
    const auto dir = fresh_dir();
    std::string id;
    std::string lesson_before;
    std::string live_stream;
    std::string audio_url;
    std::string audio_before;
    {
        auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
        llm->push_text(podclass::testing::valid_lesson_json());
        BackendRun first(dir, llm);
        auto c = first.client();
        const auto created = c.Post(
            "/api/v1/lessons", R"({"notes":"Explain Ohm's law in simple words.","level":"school"})",
            "application/json");
        ASSERT_TRUE(created);
        ASSERT_EQ(created->status, 202);
        id = json::parse(created->body)["id"].get<std::string>();
        live_stream = read_stream(c, "/api/v1/lessons/" + id + "/events");
        ASSERT_NE(live_stream.find("event: lesson.completed"), std::string::npos);
        const auto got = c.Get("/api/v1/lessons/" + id);
        ASSERT_TRUE(got);
        lesson_before = got->body;
        audio_url = json::parse(lesson_before)["segments"][0]["audio_url"].get<std::string>();
        const auto audio = c.Get(audio_url);
        ASSERT_TRUE(audio);
        ASSERT_EQ(audio->status, 200);
        audio_before = audio->body;
        ASSERT_GT(audio_before.size(), 44U);
    }  // first server and database connection are gone

    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();  // no scripted answers: no
                                                                        // LLM call may happen
    BackendRun second(dir, llm);
    EXPECT_EQ(second.recovered(), 0);
    auto c = second.client();

    const auto got = c.Get("/api/v1/lessons/" + id);
    ASSERT_TRUE(got);
    const auto before = json::parse(lesson_before);
    const auto after = json::parse(got->body);
    EXPECT_EQ(after["status"], "completed");
    EXPECT_EQ(after["segments"], before["segments"]);
    EXPECT_EQ(after["title"], before["title"]);

    const auto audio = c.Get(audio_url);
    ASSERT_TRUE(audio);
    EXPECT_EQ(audio->body, audio_before);  // identical bytes

    // The hub is empty now: the stream is rebuilt from the database, byte for byte.
    const auto replay = read_stream(c, "/api/v1/lessons/" + id + "/events");
    EXPECT_EQ(replay, live_stream);
    EXPECT_TRUE(llm->requests.empty());
}

TEST(Persistence, ALessonInterruptedByACrashIsMarkedFailedAfterRestart) {
    const auto dir = fresh_dir();
    std::string id;
    {
        // Simulate a crash: a row left "generating" with nobody working on it.
        std::filesystem::create_directories(dir);
        auto repo =
            std::move(storage::SqliteLessonRepository::open({dir / "podclass.db", {}})).value();
        id = "lsn_00000000000000aa";
        ASSERT_TRUE(repo->create({id, "en", "school", ""}));
    }
    BackendRun run(dir, std::make_shared<podclass::testing::FakeLlmProvider>());
    EXPECT_EQ(run.recovered(), 1);
    auto c = run.client();
    const auto got = c.Get("/api/v1/lessons/" + id);
    ASSERT_TRUE(got);
    const auto lesson = json::parse(got->body);
    EXPECT_EQ(lesson["status"], "failed");
    EXPECT_NE(lesson["error"]["message"].get<std::string>().find("stopped"), std::string::npos);
    const auto stream = read_stream(c, "/api/v1/lessons/" + id + "/events");
    EXPECT_NE(stream.find("event: lesson.failed"),
              std::string::npos);  // a client reconnecting is told it ended
}
