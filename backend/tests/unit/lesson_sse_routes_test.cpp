#include <gtest/gtest.h>

#include <atomic>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <filesystem>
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

inline int next_dir_number() {
    static std::atomic<int> n{0};
    return n++;
}

class CollectSink final : public StreamSink {
public:
    bool write(std::string_view chunk) override {
        text.append(chunk);
        return ++writes <= max_writes;
    }
    std::string text;
    int writes = 0;
    int max_writes = 1000000;
};

// A blocking LLM so a lesson stays "generating" until released.
class GateLlm final : public providers::ILLMProvider {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "gate"; }
    Result<providers::LlmResponse> complete(const providers::LlmRequest&,
                                            std::stop_token token) override {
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
    std::atomic<bool> released{false};
};

struct Rig {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("podclass_sseroutes_" + std::to_string(::getpid()) + "_" +
                                 std::to_string(next_dir_number()));
    std::shared_ptr<storage::ILessonRepository> repo;
    std::shared_ptr<services::EventHub> hub = std::make_shared<services::EventHub>();
    std::shared_ptr<GateLlm> llm = std::make_shared<GateLlm>();
    std::shared_ptr<services::LessonService> service;
    std::unique_ptr<ApiGateway> gateway;

    explicit Rig(std::size_t max_streams = 8) {
        std::filesystem::remove_all(dir);
        repo = std::move(storage::SqliteLessonRepository::open({})).value();
        service = std::make_shared<services::LessonService>(
            repo, std::make_shared<storage::AudioStore>(dir), llm,
            std::make_shared<podclass::testing::FakeTtsEngine>(),
            services::LessonServiceOptions{1, 4}, hub);
        Router router;
        LessonRouteOptions options;
        options.max_streams = max_streams;
        options.keepalive = 20ms;
        register_lesson_routes(router, service, repo, hub, options);
        GatewayOptions gw;
        gw.rate_burst = 1000;
        gateway = std::make_unique<ApiGateway>(std::move(router), gw);
    }
    ~Rig() {
        llm->released = true;
        service->shutdown();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    ApiResponse call(Method m, const std::string& path,
                     std::map<std::string, std::string> headers = {},
                     std::map<std::string, std::string> query = {}, std::stop_token stop = {}) {
        ApiRequest r;
        r.method = m;
        r.path = path;
        r.headers = std::move(headers);
        r.query = std::move(query);
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        r.server_stop = stop;
        return gateway->handle(std::move(r));
    }
    std::string start() {
        const auto id = service->start({"Explain Ohm's law in simple words.", "en", "school", ""});
        EXPECT_TRUE(id);
        return id.value_or("");
    }
};

int count(const std::string& text, const std::string& needle) {
    int n = 0;
    for (auto pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1)) {
        ++n;
    }
    return n;
}

}  // namespace

TEST(SseRoutes, StreamsAFinishedLessonFromTheDatabaseAndEnds) {
    Rig rig;
    rig.llm->released = true;
    const auto id = rig.start();
    while (rig.repo->get(id)->status == storage::LessonStatus::Generating) {
        std::this_thread::sleep_for(2ms);
    }
    // A fresh hub that knows nothing, as after a restart.
    auto cold = std::make_shared<services::EventHub>();
    Router router;
    register_lesson_routes(router, rig.service, rig.repo, cold);
    ApiGateway gateway(std::move(router), GatewayOptions{});
    ApiRequest request;
    request.method = Method::Get;
    request.path = "/api/v1/lessons/" + id + "/events";
    request.client_ip = "1.2.3.4";
    auto response = gateway.handle(std::move(request));
    ASSERT_EQ(response.status, 200);
    EXPECT_EQ(response.content_type, "text/event-stream");
    ASSERT_TRUE(response.stream);
    CollectSink sink;
    response.stream(sink);
    EXPECT_EQ(count(sink.text, "event: segment.ready"), 3);
    EXPECT_EQ(count(sink.text, "event: lesson.completed"), 1);
    EXPECT_EQ(sink.text.rfind("retry: 3000", 0), 0U);
}

TEST(SseRoutes, LastEventIdResumesAfterThatEvent) {
    Rig rig;
    rig.llm->released = true;
    const auto id = rig.start();
    while (rig.repo->get(id)->status == storage::LessonStatus::Generating) {
        std::this_thread::sleep_for(2ms);
    }
    auto response =
        rig.call(Method::Get, "/api/v1/lessons/" + id + "/events", {{"last-event-id", "4"}});
    CollectSink sink;
    response.stream(sink);
    EXPECT_EQ(count(sink.text, "event: segment.ready"), 0);
    EXPECT_EQ(count(sink.text, "id: 5\nevent: lesson.completed"), 1);

    auto by_query =
        rig.call(Method::Get, "/api/v1/lessons/" + id + "/events", {}, {{"last_event_id", "2"}});
    CollectSink sink2;
    by_query.stream(sink2);
    EXPECT_EQ(count(sink2.text, "event: segment.ready"), 2);  // ids 3 and 4
}

TEST(SseRoutes, ALiveStreamDeliversEventsAsTheyHappenThenEnds) {
    Rig rig;
    const auto id = rig.start();  // blocked in the LLM
    auto response = rig.call(Method::Get, "/api/v1/lessons/" + id + "/events");
    ASSERT_EQ(response.status, 200);
    std::jthread release([&] {
        std::this_thread::sleep_for(60ms);
        rig.llm->released = true;
    });
    CollectSink sink;
    response.stream(sink);
    EXPECT_GE(count(sink.text, ": keepalive"), 1);  // quiet while the LLM worked
    EXPECT_EQ(count(sink.text, "event: segment.ready"), 3);
    EXPECT_EQ(count(sink.text, "event: lesson.completed"), 1);
}

TEST(SseRoutes, AClientThatDisconnectsEndsTheHandler) {
    Rig rig;
    rig.llm->released = true;
    const auto id = rig.start();
    auto response = rig.call(Method::Get, "/api/v1/lessons/" + id + "/events");
    CollectSink sink;
    sink.max_writes = 1;    // second write fails
    response.stream(sink);  // must return, not loop
    SUCCEED();
}

TEST(SseRoutes, ServerStopEndsAnIdleStream) {
    Rig rig;
    const auto id = rig.start();  // never finishes by itself
    std::stop_source stop;
    auto response =
        rig.call(Method::Get, "/api/v1/lessons/" + id + "/events", {}, {}, stop.get_token());
    std::jthread stopper([&] {
        std::this_thread::sleep_for(50ms);
        stop.request_stop();
    });
    CollectSink sink;
    const auto start = std::chrono::steady_clock::now();
    response.stream(sink);
    EXPECT_LT(std::chrono::steady_clock::now() - start, 3s);
}

TEST(SseRoutes, UnknownOrMalformedLessonIsNotFound) {
    Rig rig;
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/lessons/lsn_0000000000000000/events").status, 404);
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/lessons/not-an-id/events").status, 404);
}

TEST(SseRoutes, TooManyOpenStreamsIsRateLimitedAndTheSlotIsReleased) {
    Rig rig(1);
    const auto id = rig.start();
    auto first = rig.call(Method::Get, "/api/v1/lessons/" + id + "/events");
    ASSERT_EQ(first.status, 200);
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/lessons/" + id + "/events").status, 429);
    first = ApiResponse{};  // destroying the response frees the slot
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/lessons/" + id + "/events").status, 200);
}

TEST(SseRoutes, CancelStopsARunningLesson) {
    Rig rig;
    const auto id = rig.start();
    const auto response = rig.call(Method::Post, "/api/v1/lessons/" + id + "/cancel");
    ASSERT_EQ(response.status, 202);
    EXPECT_EQ(json::parse(response.body)["status"], "cancelling");
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (rig.repo->get(id)->status == storage::LessonStatus::Generating &&
           std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(2ms);
    }
    EXPECT_EQ(rig.repo->get(id)->status, storage::LessonStatus::Cancelled);
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/lessons/" + id + "/cancel").status, 409);
}

TEST(SseRoutes, CancelOfAnUnknownLessonIsNotFound) {
    Rig rig;
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/lessons/lsn_0000000000000000/cancel").status, 404);
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/lessons/bad/cancel").status, 404);
}
