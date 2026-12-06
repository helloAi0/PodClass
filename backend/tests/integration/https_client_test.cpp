// Integration tests: the real HttpsClient and GeminiProvider against a local
// cpp-httplib server on 127.0.0.1 (random port). No internet, no API key.
#include "transport/https_client.hpp"

#include <gtest/gtest.h>
#include <httplib.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>

#include "fakes/fake_tts_engine.hpp"
#include "jobs/cancellable_job.hpp"
#include "providers/gemini/gemini_provider.hpp"
#include "services/explanation_engine.hpp"
#include "services/lesson_audio.hpp"

namespace {

using namespace std::chrono_literals;
using podclass::ErrorCode;
using podclass::providers::HttpRequest;
using podclass::transport::HttpsClient;

// Starts a server in the background on a free port; stops it on destruction (RAII).
class LocalServer {
public:
    LocalServer() {
        server_.Post("/echo", [](const httplib::Request& req, httplib::Response& res) {
            nlohmann::json out = {{"body", req.body},
                                  {"api_key_header", req.get_header_value("x-goog-api-key")},
                                  {"content_type", req.get_header_value("Content-Type")}};
            res.set_content(out.dump(), "application/json");
        });
        server_.Post("/status/429", [](const httplib::Request&, httplib::Response& res) {
            res.status = 429;
            res.set_content(R"({"error":{"message":"quota","status":"RESOURCE_EXHAUSTED"}})",
                            "application/json");
        });
        server_.Post("/slow", [](const httplib::Request&, httplib::Response& res) {
            std::this_thread::sleep_for(3s);
            res.set_content("{}", "application/json");
        });
        server_.Post("/v1beta/models/test-model:generateContent", [](const httplib::Request& req,
                                                                     httplib::Response& res) {
            const auto body = nlohmann::json::parse(req.body);
            const std::string question = body["contents"][0]["parts"][0]["text"].get<std::string>();
            nlohmann::json reply = {
                {"candidates",
                 {{{"content", {{"parts", {{{"text", "echo: " + question}}}}}},
                   {"finishReason", "STOP"}}}},
                {"usageMetadata", {{"promptTokenCount", 7}, {"candidatesTokenCount", 3}}}};
            res.set_content(reply.dump(), "application/json");
        });
        // A fake Gemini that answers with a lesson, and records the schema it was sent.
        server_.Post("/v1beta/models/lesson-model:generateContent",
                     [this](const httplib::Request& req, httplib::Response& res) {
                         last_body_ = nlohmann::json::parse(req.body);
                         const std::string lesson = R"({"title":"Ohm's Law","language":"en",
                           "level":"undergraduate","segments":[
                           {"kind":"introduction","display_text":"V, I, R","spoken_text":"Meet voltage."},
                           {"kind":"equation_walkthrough","display_text":"$$V = IR$$","spoken_text":"Voltage equals current times resistance."},
                           {"kind":"recap","display_text":"V = IR","spoken_text":"That is Ohm's law."}]})";
                         nlohmann::json reply = {{"candidates",
                                                  {{{"content", {{"parts", {{{"text", lesson}}}}}},
                                                    {"finishReason", "STOP"}}}}};
                         res.set_content(reply.dump(), "application/json");
                     });
        port_ = server_.bind_to_any_port("127.0.0.1");
        thread_ = std::jthread([this] { server_.listen_after_bind(); });
        server_.wait_until_ready();
    }
    ~LocalServer() { server_.stop(); }
    LocalServer(const LocalServer&) = delete;
    LocalServer& operator=(const LocalServer&) = delete;
    LocalServer(LocalServer&&) = delete;
    LocalServer& operator=(LocalServer&&) = delete;

    [[nodiscard]] std::string url(const std::string& path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }

    nlohmann::json last_body_;  // written by the server thread; read after the call returns

private:
    httplib::Server server_;
    int port_ = 0;
    std::jthread thread_;  // declared last: joined before server_ is destroyed
};

HttpRequest post(const std::string& url, std::string body = "{}") {
    HttpRequest r;
    r.url = url;
    r.body = std::move(body);
    r.headers = {{"Content-Type", "application/json"}, {"x-goog-api-key", "k"}};
    r.timeout = 10s;
    return r;
}

TEST(HttpsClient, PostsBodyAndHeaders) {
    LocalServer server;
    HttpsClient client;
    const auto r = client.send(post(server.url("/echo"), R"({"x":1})"), std::stop_token{});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->status, 200);
    const auto echo = nlohmann::json::parse(r->body);
    EXPECT_EQ(echo["body"], R"({"x":1})");
    EXPECT_EQ(echo["api_key_header"], "k");
    EXPECT_EQ(echo["content_type"], "application/json");
}

TEST(HttpsClient, LoopbackBypassesTheConfiguredProxy) {
    // A corporate HTTPS_PROXY must not capture traffic to the local llama-server.
    LocalServer server;
    podclass::transport::HttpsClientOptions options;
    options.proxy = "http://127.0.0.1:9";  // nothing listens there
    HttpsClient client(options);
    const auto r = client.send(post(server.url("/echo"), R"({"x":1})"), std::stop_token{});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->status, 200);
}

TEST(HttpsClient, ReturnsErrorStatusesAsResponsesNotErrors) {
    LocalServer server;
    HttpsClient client;
    const auto r = client.send(post(server.url("/status/429")), std::stop_token{});
    ASSERT_TRUE(r);
    EXPECT_EQ(r->status, 429);
}

TEST(HttpsClient, ConnectionRefusedIsProviderUnavailable) {
    HttpsClient client;
    // Port 1 on localhost: nothing listens there.
    const auto r = client.send(post("http://127.0.0.1:1/x"), std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ProviderUnavailable);
}

TEST(HttpsClient, RefusesPlainHttpToRemoteHosts) {
    HttpsClient client;
    const auto r = client.send(post("http://example.com/x"), std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
}

TEST(HttpsClient, ReadTimeoutIsTimeout) {
    LocalServer server;
    HttpsClient client;
    auto request = post(server.url("/slow"));
    request.timeout = 1s;
    const auto r = client.send(request, std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Timeout);
}

TEST(HttpsClient, StopTokenAbortsAnInFlightRequestQuickly) {
    LocalServer server;
    HttpsClient client;
    std::optional<podclass::Result<podclass::providers::HttpResponse>> outcome;
    podclass::jobs::CancellableJob job([&](std::stop_token token) {
        outcome.emplace(client.send(post(server.url("/slow")), token));
    });
    std::this_thread::sleep_for(200ms);  // the server is now sleeping for 3 s
    const auto start = std::chrono::steady_clock::now();
    job.request_stop();
    ASSERT_TRUE(job.wait_for(5s));
    EXPECT_LT(std::chrono::steady_clock::now() - start, 1500ms);  // well before the 3 s reply
    ASSERT_TRUE(outcome.has_value());
    ASSERT_FALSE(*outcome);
    EXPECT_EQ(outcome->error().code, ErrorCode::Cancelled);
}

TEST(GeminiEndToEnd, ProviderAndHttpsClientWorkTogether) {
    LocalServer server;
    podclass::providers::gemini::GeminiConfig config;
    config.api_key = "local-test";
    config.model = "test-model";
    config.base_url = server.url("/v1beta");
    podclass::providers::gemini::GeminiProvider gemini(config, std::make_shared<HttpsClient>());

    podclass::providers::LlmRequest request;
    request.system_instruction = "be brief";
    request.user_content = "What is F = ma?";
    const auto r = gemini.complete(request, std::stop_token{});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->text, "echo: What is F = ma?");
    EXPECT_EQ(r->input_tokens, 7);
}

TEST(LessonEndToEnd, EngineGeminiAndHttpsClientProduceAValidatedLesson) {
    LocalServer server;
    podclass::providers::gemini::GeminiConfig config;
    config.api_key = "local-test";
    config.model = "lesson-model";
    config.base_url = server.url("/v1beta");
    auto gemini = std::make_shared<podclass::providers::gemini::GeminiProvider>(
        config, std::make_shared<HttpsClient>());
    const podclass::services::ExplanationEngine engine(gemini);

    const auto r = engine.generate("Ohm's law: V = IR.", {}, std::stop_token{});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->lesson.title, "Ohm's Law");
    EXPECT_EQ(r->attempts, 1);
    // What actually went over the wire: notes in source_material, schema attached.
    const auto& body = server.last_body_;
    EXPECT_EQ(body["generationConfig"]["responseMimeType"], "application/json");
    EXPECT_EQ(body["generationConfig"]["responseJsonSchema"]["properties"]["segments"]["maxItems"],
              12);
    EXPECT_EQ(body["contents"][0]["parts"][0]["text"].get<std::string>().find("<source_material>"),
              0U);
}

TEST(NotesToAudioEndToEnd, NotesBecomeLessonThenOneWavPerSegmentAndManifest) {
    LocalServer server;
    podclass::providers::gemini::GeminiConfig config;
    config.api_key = "local-test";
    config.model = "lesson-model";
    config.base_url = server.url("/v1beta");
    auto gemini = std::make_shared<podclass::providers::gemini::GeminiProvider>(
        config, std::make_shared<HttpsClient>());
    const podclass::services::ExplanationEngine engine(gemini);
    const auto lesson = engine.generate("Ohm's law: V = IR.", {}, std::stop_token{});
    ASSERT_TRUE(lesson) << lesson.error().message;

    podclass::testing::FakeTtsEngine tts;
    const auto dir = std::filesystem::temp_directory_path() / "podclass_e2e_audio";
    std::filesystem::remove_all(dir);
    const auto audio = podclass::services::render_lesson_audio(lesson->lesson, tts, dir, {}, {});
    ASSERT_TRUE(audio) << audio.error().message;
    ASSERT_TRUE(podclass::services::write_manifest(lesson->lesson, *audio, dir));

    EXPECT_EQ(audio->size(), lesson->lesson.segments.size());
    for (const auto& segment : *audio) {
        EXPECT_GT(std::filesystem::file_size(segment.file), 44U);
    }
    EXPECT_TRUE(std::filesystem::exists(dir / "manifest.json"));
    std::filesystem::remove_all(dir);
}

}  // namespace
