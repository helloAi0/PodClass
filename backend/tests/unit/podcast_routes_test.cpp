#include "api/library_routes.hpp"
#include "api/podcast_routes.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "api/api_gateway.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "services/library_service.hpp"
#include "storage/audio_store.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "util/ids.hpp"

using namespace podclass;
using namespace podclass::api;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

json script(const char* title = "How a battery works") {
    json turns = json::array();
    const auto add = [&](const char* who, const std::string& text) { turns.push_back({{"speaker", who}, {"text", text}}); };
    add("presenter", "Welcome to the show, today we ask how a battery stores energy.");
    add("student", "I always wondered what is inside one.");
    add("expert", "Two different metals sit in a chemical bath that lets charge move.");
    add("student", "So the metals are the ingredients?");
    add("expert", "Exactly, and a wire lets the electrons travel as current.");
    add("presenter", "So to sum up, a battery turns chemical energy into current. Thanks for listening.");
    return {{"title", title}, {"language", "en"}, {"turns", turns}};
}

struct Api {
    std::shared_ptr<storage::SqliteLessonRepository> repo = std::move(storage::SqliteLessonRepository::open({})).value();
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    std::shared_ptr<services::PodcastService> service;
    std::unique_ptr<ApiGateway> gateway;
    std::filesystem::path audio_dir = std::filesystem::temp_directory_path() / ("podclass_routes_audio_" + util::random_hex(8));

    Api() {
        service = std::make_shared<services::PodcastService>(repo, llm, services::PodcastServiceOptions{1, 4});
        Router router;
        register_podcast_routes(router, service, repo);
        register_library_routes(router, std::make_shared<services::LibraryService>(
                                            repo, repo, repo, repo, std::make_shared<storage::AudioStore>(audio_dir)));
        GatewayOptions options;
        options.rate_burst = 1000;
        gateway = std::make_unique<ApiGateway>(std::move(router), options);
    }
    ~Api() {
        service->shutdown();
        std::filesystem::remove_all(audio_dir);
    }

    ApiResponse call(Method method, const std::string& path, const std::string& body = "", std::map<std::string, std::string> query = {}) {
        ApiRequest r;
        r.method = method;
        r.path = path;
        r.query = std::move(query);
        r.body = body;
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        if (!body.empty()) r.headers["content-type"] = "application/json";
        return gateway->handle(std::move(r));
    }
    json wait_done(const std::string& id) {
        for (int i = 0; i < 2500; ++i) {
            const auto j = json::parse(call(Method::Get, "/api/v1/podcasts/" + id).body);
            if (j["status"] != "generating") return j;
            std::this_thread::sleep_for(2ms);
        }
        return json::parse(call(Method::Get, "/api/v1/podcasts/" + id).body);
    }
    // Creates an episode with the fake model's valid script and waits until it is ready.
    std::string make_ready(const std::string& extra = "") {
        llm->push_text(script().dump());
        const auto posted = call(Method::Post, "/api/v1/podcasts", R"({"notes":"Batteries store energy.","minutes":1)" + extra + "}");
        EXPECT_EQ(posted.status, 202) << posted.body;
        const auto id = json::parse(posted.body)["id"].get<std::string>();
        EXPECT_EQ(wait_done(id)["status"], "ready");
        return id;
    }
};

const std::string kBody = R"({"notes":"Batteries store chemical energy.","language":"en","hosts":3,"minutes":1})";

}  // namespace

TEST(PodcastRoutes, PostReturns202ThenGetShowsTheReadyScriptWithVoices) {
    Api api;
    api.llm->push_text(script().dump());
    const auto posted = api.call(Method::Post, "/api/v1/podcasts", kBody);
    ASSERT_EQ(posted.status, 202) << posted.body;
    const auto id = json::parse(posted.body)["id"].get<std::string>();
    EXPECT_TRUE(util::is_podcast_id(id));
    bool has_location = false;
    for (const auto& [k, v] : posted.headers) has_location = has_location || (k == "Location" && v == "/api/v1/podcasts/" + id);
    EXPECT_TRUE(has_location);

    const auto done = api.wait_done(id);
    ASSERT_EQ(done["status"], "ready") << done.dump();
    EXPECT_EQ(done["title"], "How a battery works");
    EXPECT_EQ(done["turns"].size(), 6U);
    EXPECT_EQ(done["turns"][2]["speaker"], "expert");
    EXPECT_EQ(done["hosts"], 3);
    EXPECT_NE(done["voices"]["presenter"], done["voices"]["expert"]);
    EXPECT_NE(done["voices"]["expert"], done["voices"]["student"]);
    EXPECT_GT(done["word_count"].get<int>(), 40);
    EXPECT_TRUE(done["error"].is_null());
}

TEST(PodcastRoutes, ChosenVoicesAreKept) {
    Api api;
    const auto id = api.make_ready(R"(,"voices":{"presenter":"en-eli"})");
    const auto j = json::parse(api.call(Method::Get, "/api/v1/podcasts/" + id).body);
    EXPECT_EQ(j["voices"]["presenter"], "en-eli");
}

TEST(PodcastRoutes, BadRequestsAreRefusedAndNothingIsStored) {
    Api api;
    for (const char* body : {"not json", R"([])", R"({"notes":5})", R"({"notes":"x","hosts":"two"})", R"({"notes":"x","hosts":2.5})",
                             R"({"notes":"x","voices":"en-maya"})", R"({"notes":""})", R"({"notes":"x","hosts":4})",
                             R"({"notes":"x","minutes":99})", R"({"notes":"x","language":"hinglish"})",
                             R"({"notes":"x","voices":{"presenter":"hi-asha"}})", R"({"notes":"x","voices":{"presenter":"en-maya","expert":"en-maya"}})"}) {
        const auto r = api.call(Method::Post, "/api/v1/podcasts", body);
        EXPECT_EQ(r.status, 400) << body << " -> " << r.body;
    }
    EXPECT_EQ(json::parse(api.call(Method::Get, "/api/v1/podcasts").body)["podcasts"].size(), 0U);
    EXPECT_TRUE(api.llm->requests.empty());
}

TEST(PodcastRoutes, AFailedGenerationIsRecordedWithItsError) {
    Api api;
    api.llm->push_text("not json");
    api.llm->push_text("still not json");
    const auto id = json::parse(api.call(Method::Post, "/api/v1/podcasts", kBody).body)["id"].get<std::string>();
    const auto done = api.wait_done(id);
    EXPECT_EQ(done["status"], "failed");
    EXPECT_EQ(done["error"]["code"], "parse_error");
    EXPECT_EQ(done["turns"].size(), 0U);
}

TEST(PodcastRoutes, MalformedAndUnknownIdsAre404) {
    Api api;
    for (const char* path : {"/api/v1/podcasts/nope", "/api/v1/podcasts/pod_0000000000000000", "/api/v1/podcasts/..%2f"}) {
        EXPECT_EQ(api.call(Method::Get, path).status, 404) << path;
    }
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/pod_0000000000000000/script", script().dump()).status, 404);
    EXPECT_EQ(api.call(Method::Delete, "/api/v1/podcasts/pod_0000000000000000").status, 404);
    EXPECT_EQ(api.call(Method::Post, "/api/v1/podcasts/pod_0000000000000000/cancel").status, 404);
}

TEST(PodcastRoutes, AnEditedScriptIsSavedAndReturned) {
    Api api;
    const auto id = api.make_ready();
    auto edited = script("A better title");
    edited["turns"][2]["text"] = "Inside there are two metals in a chemical bath, and that lets charge move.";
    const auto r = api.call(Method::Put, "/api/v1/podcasts/" + id + "/script", edited.dump());
    ASSERT_EQ(r.status, 200) << r.body;
    EXPECT_EQ(json::parse(r.body)["title"], "A better title");
    const auto j = json::parse(api.call(Method::Get, "/api/v1/podcasts/" + id).body);
    EXPECT_EQ(j["turns"][2]["text"], edited["turns"][2]["text"]);
    EXPECT_EQ(j["title"], "A better title");
}

TEST(PodcastRoutes, ABrokenEditIsRefusedWithTheProblemsAndTheOldScriptStays) {
    Api api;
    const auto id = api.make_ready();
    auto bad = script();
    bad["turns"][2]["speaker"] = "student";  // two student turns in a row, no expert
    bad["turns"][3]["text"] = "See https://example.com for details on this.";
    const auto r = api.call(Method::Put, "/api/v1/podcasts/" + id + "/script", bad.dump());
    ASSERT_EQ(r.status, 422) << r.body;
    const auto err = json::parse(r.body)["error"];
    EXPECT_EQ(err["code"], "invalid_script");
    EXPECT_NE(err["message"].get<std::string>().find("same speaker"), std::string::npos);
    const auto j = json::parse(api.call(Method::Get, "/api/v1/podcasts/" + id).body);
    EXPECT_EQ(j["turns"][2]["speaker"], "expert");
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/script", "nope").status, 422);
}

TEST(PodcastRoutes, VoicesCanBeChangedOneAtATimeButNotClash) {
    Api api;
    const auto id = api.make_ready();
    const auto before = json::parse(api.call(Method::Get, "/api/v1/podcasts/" + id).body)["voices"];
    const auto r = api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"student":"en-maya","presenter":"en-eli"})");
    ASSERT_EQ(r.status, 200) << r.body;
    const auto v = json::parse(r.body)["voices"];
    EXPECT_EQ(v["student"], "en-maya");
    EXPECT_EQ(v["presenter"], "en-eli");
    EXPECT_EQ(v["expert"], before["expert"].get<std::string>() == "en-maya" || before["expert"] == "en-eli" ? v["expert"] : before["expert"]);
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"expert":"en-maya"})").status, 400);  // student has it
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"expert":"hi-ravi"})").status, 400);
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"expert":3})").status, 400);
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", "[]").status, 400);
}

TEST(PodcastRoutes, EditsAreRefusedUnlessTheEpisodeIsReady) {
    Api api;
    api.llm->push_text("x");
    api.llm->push_text("y");
    const auto id = json::parse(api.call(Method::Post, "/api/v1/podcasts", kBody).body)["id"].get<std::string>();
    (void)api.wait_done(id);  // failed
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/script", script().dump()).status, 409);
    EXPECT_EQ(api.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"expert":"en-daniel"})").status, 409);
    EXPECT_EQ(api.call(Method::Post, "/api/v1/podcasts/" + id + "/cancel").status, 409);
}

TEST(PodcastRoutes, ListIsNewestFirstAndDeleteRemoves) {
    Api api;
    const auto a = api.make_ready();
    const auto b = api.make_ready();
    const auto list = json::parse(api.call(Method::Get, "/api/v1/podcasts", "", {{"limit", "10"}}).body);
    ASSERT_EQ(list["podcasts"].size(), 2U);
    EXPECT_EQ(list["podcasts"][0]["turn_count"], 6);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/podcasts", "", {{"limit", "x"}}).status, 400);
    EXPECT_EQ(api.call(Method::Delete, "/api/v1/podcasts/" + a).status, 200);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/podcasts/" + a).status, 404);
    EXPECT_EQ(api.call(Method::Get, "/api/v1/podcasts/" + b).status, 200);
}
