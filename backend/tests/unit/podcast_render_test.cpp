#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <set>
#include <thread>

#include "api/api_gateway.hpp"
#include "api/audio_routes.hpp"
#include "api/library_routes.hpp"
#include "api/podcast_routes.hpp"
#include "audio/episode.hpp"
#include "fakes/fake_llm_provider.hpp"
#include "fakes/fake_tts_engine.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "util/ids.hpp"

using namespace podclass;
using namespace podclass::api;
using namespace std::chrono_literals;
using nlohmann::json;

namespace {

json script() {
    json turns = json::array();
    const auto add = [&](const char* who, const std::string& text) { turns.push_back({{"speaker", who}, {"text", text}}); };
    add("presenter", "Welcome to the show, today we ask how a battery stores energy.");
    add("student", "I always wondered what is inside one.");
    add("expert", "Two different metals sit in a chemical bath that lets charge move.");
    add("student", "So the metals are the ingredients?");
    add("expert", "Exactly, and a wire lets the electrons travel as current.");
    add("presenter", "So to sum up, a battery turns chemical energy into current. Thanks for listening.");
    return {{"title", "How a battery works"}, {"language", "en"}, {"turns", turns}};
}

// A voice that never finishes until it is cancelled, so an episode stays "rendering".
class StuckTts final : public providers::ITTSEngine {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "stuck"; }
    Result<audio::AudioClip> synthesize(const providers::TtsRequest&, std::stop_token token) override {
        started = true;
        while (!token.stop_requested()) std::this_thread::sleep_for(1ms);
        return Error{ErrorCode::Cancelled, "stopped"};
    }
    std::atomic<bool> started{false};
};

class CollectSink final : public StreamSink {
public:
    bool write(std::string_view chunk) override {
        text.append(chunk);
        return true;
    }
    std::string text;
};

struct Rig {
    std::filesystem::path dir;
    std::shared_ptr<storage::SqliteLessonRepository> repo = std::move(storage::SqliteLessonRepository::open({})).value();
    std::shared_ptr<podclass::testing::FakeLlmProvider> llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    std::shared_ptr<storage::AudioStore> store;
    std::shared_ptr<services::EventHub> hub = std::make_shared<services::EventHub>();
    std::shared_ptr<providers::ITTSEngine> tts;
    std::shared_ptr<podclass::testing::FakeTtsEngine> fake = std::make_shared<podclass::testing::FakeTtsEngine>();
    std::shared_ptr<services::PodcastService> service;
    std::unique_ptr<ApiGateway> gateway;

    explicit Rig(std::shared_ptr<providers::ITTSEngine> engine = nullptr, bool with_voice = true) {
        static std::atomic<int> n{0};
        dir = std::filesystem::temp_directory_path() /
              ("podclass_render_" + std::to_string(n++) + "_" + std::to_string(std::filesystem::file_time_type::clock::now().time_since_epoch().count()));
        store = std::make_shared<storage::AudioStore>(dir);
        tts = engine ? engine : std::static_pointer_cast<providers::ITTSEngine>(fake);
        service = std::make_shared<services::PodcastService>(
            repo, llm, services::PodcastServiceOptions{1, 4}, services::PodcastRenderDeps{with_voice ? tts : nullptr, store, hub});
        Router router;
        register_podcast_routes(router, service, repo, hub);
        register_library_routes(router, std::make_shared<services::LibraryService>(repo, repo, repo, repo, store));
        register_audio_routes(router, store);
        GatewayOptions options;
        options.rate_burst = 10000;
        gateway = std::make_unique<ApiGateway>(std::move(router), options);
    }
    ~Rig() {
        service->shutdown();
        std::filesystem::remove_all(dir);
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
    json get(const std::string& id) { return json::parse(call(Method::Get, "/api/v1/podcasts/" + id).body); }
    json wait(const std::string& id, const char* what, bool render) {
        for (int i = 0; i < 3000; ++i) {
            const auto j = get(id);
            if ((render ? j["audio"]["status"] : j["status"]) != what) {
                if (j["audio"]["status"] != "rendering" && j["status"] != "generating") return j;
            } else {
                return j;
            }
            std::this_thread::sleep_for(2ms);
        }
        return get(id);
    }
    std::string make_ready(const std::string& extra = "") {
        llm->push_text(script().dump());
        const auto posted = call(Method::Post, "/api/v1/podcasts", R"({"notes":"Batteries.","minutes":1)" + extra + "}");
        EXPECT_EQ(posted.status, 202) << posted.body;
        const auto id = json::parse(posted.body)["id"].get<std::string>();
        EXPECT_EQ(wait(id, "ready", false)["status"], "ready");
        return id;
    }
    json render_and_wait(const std::string& id) {
        const auto r = call(Method::Post, "/api/v1/podcasts/" + id + "/render");
        EXPECT_EQ(r.status, 202) << r.body;
        return wait(id, "done", true);
    }
    std::vector<std::uint8_t> fetch_audio(const std::string& url) {
        const auto r = call(Method::Get, url);
        EXPECT_EQ(r.status, 200) << url;
        return {r.body.begin(), r.body.end()};
    }
    std::string events(const std::string& id) {
        ApiRequest r;
        r.method = Method::Get;
        r.path = "/api/v1/podcasts/" + id + "/events";
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        auto response = gateway->handle(std::move(r));
        EXPECT_EQ(response.status, 200);
        CollectSink sink;
        if (response.stream) response.stream(sink);
        return sink.text;
    }
};

}  // namespace

TEST(PodcastRender, VoicesEveryTurnWithTheHostsVoiceAndJoinsThemIntoOneEpisode) {
    Rig rig;
    const auto id = rig.make_ready();
    const auto done = rig.render_and_wait(id);
    ASSERT_EQ(done["audio"]["status"], "done") << done.dump();

    // one distinct voice (speaker id) per role
    ASSERT_EQ(rig.fake->requests.size(), 6U);
    EXPECT_EQ(rig.fake->requests[0].speaker_id, rig.fake->requests[5].speaker_id);  // presenter
    EXPECT_EQ(rig.fake->requests[2].speaker_id, rig.fake->requests[4].speaker_id);  // expert
    EXPECT_EQ(rig.fake->requests[1].speaker_id, rig.fake->requests[3].speaker_id);  // student
    std::set<int> ids{rig.fake->requests[0].speaker_id, rig.fake->requests[1].speaker_id, rig.fake->requests[2].speaker_id};
    EXPECT_EQ(ids.size(), 3U);

    // the episode is the turns plus five 400 ms pauses
    int turns_ms = 0;
    for (const auto& t : done["turns"]) {
        ASSERT_TRUE(t["audio_url"].is_string());
        turns_ms += t["duration_ms"].get<int>();
    }
    EXPECT_NEAR(done["audio"]["duration_ms"].get<int>(), turns_ms + 5 * audio::kTurnPauseMilliseconds, 10);
    const auto bytes = rig.fetch_audio(done["audio"]["url"]);
    auto pcm = audio::parse_pcm16_wav(bytes);
    ASSERT_TRUE(pcm);
    EXPECT_NEAR(static_cast<double>(pcm->samples.size()) / pcm->sample_rate * 1000.0, done["audio"]["duration_ms"].get<double>(), 10.0);
}

TEST(PodcastRender, TheEventStreamListsTurnsThenTheEpisodeAndReplaysAfterAnyRestart) {
    Rig rig;
    const auto id = rig.make_ready();
    (void)rig.render_and_wait(id);
    const auto live = rig.events(id);
    EXPECT_NE(live.find("event: podcast.turn.ready"), std::string::npos);
    EXPECT_NE(live.find("event: podcast.rendered"), std::string::npos);
    size_t count = 0;
    for (size_t p = live.find("podcast.turn.ready"); p != std::string::npos; p = live.find("podcast.turn.ready", p + 1)) ++count;
    EXPECT_EQ(count, 6U);
    EXPECT_LT(live.find("podcast.turn.ready"), live.find("podcast.rendered"));

    // a new server process has no hub memory: the database tells the same story
    Router router;
    register_podcast_routes(router, rig.service, rig.repo, nullptr);
    ApiGateway fresh(std::move(router), GatewayOptions{});
    ApiRequest r;
    r.method = Method::Get;
    r.path = "/api/v1/podcasts/" + id + "/events";
    r.client_ip = "1.2.3.4";
    r.request_id = "req_t";
    auto response = fresh.handle(std::move(r));
    CollectSink sink;
    response.stream(sink);
    EXPECT_NE(sink.text.find("event: podcast.rendered"), std::string::npos);
    EXPECT_NE(sink.text.find("id: 7"), std::string::npos);  // six turns, then the episode
}

TEST(PodcastRender, ResumingAfterAnEventSkipsEarlierOnes) {
    Rig rig;
    const auto id = rig.make_ready();
    (void)rig.render_and_wait(id);
    ApiRequest r;
    r.method = Method::Get;
    r.path = "/api/v1/podcasts/" + id + "/events";
    r.client_ip = "1.2.3.4";
    r.request_id = "req_t";
    r.query["last_event_id"] = "6";
    auto response = rig.gateway->handle(std::move(r));
    CollectSink sink;
    response.stream(sink);
    EXPECT_EQ(sink.text.find("podcast.turn.ready"), std::string::npos);
    EXPECT_NE(sink.text.find("podcast.rendered"), std::string::npos);
}

TEST(PodcastRender, AnEditedTurnIsVoicedAgainAndTheRestIsReused) {
    Rig rig;
    const auto id = rig.make_ready();
    const auto first = rig.render_and_wait(id);
    ASSERT_EQ(rig.fake->requests.size(), 6U);

    auto edited = script();
    edited["turns"][2]["text"] = "Inside there are two metals in a chemical bath, and that is what lets the charge move along.";
    ASSERT_EQ(rig.call(Method::Put, "/api/v1/podcasts/" + id + "/script", edited.dump()).status, 200);
    EXPECT_EQ(rig.get(id)["audio"]["status"], "none");  // the old episode no longer matches the script
    EXPECT_TRUE(rig.get(id)["audio"]["url"].is_null());

    const auto second = rig.render_and_wait(id);
    ASSERT_EQ(second["audio"]["status"], "done") << second.dump();
    EXPECT_EQ(rig.fake->requests.size(), 7U);  // only the edited turn
    EXPECT_NE(second["audio"]["url"], first["audio"]["url"]);
    EXPECT_NE(second["turns"][2]["audio_url"], first["turns"][2]["audio_url"]);
    EXPECT_EQ(second["turns"][3]["audio_url"], first["turns"][3]["audio_url"]);
    EXPECT_GT(second["audio"]["duration_ms"].get<int>(), first["audio"]["duration_ms"].get<int>());  // the edit is longer
    EXPECT_NE(rig.events(id).find("\"reused\":true"), std::string::npos);
}

TEST(PodcastRender, ChangingAVoiceVoicesEverythingAgainWithTheNewSpeaker) {
    Rig rig;
    const auto id = rig.make_ready();
    (void)rig.render_and_wait(id);
    const int old_presenter = rig.fake->requests[0].speaker_id;
    ASSERT_EQ(rig.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"presenter":"en-daniel","expert":"en-maya"})").status, 200);
    EXPECT_EQ(rig.get(id)["audio"]["status"], "none");
    const auto again = rig.render_and_wait(id);
    ASSERT_EQ(again["audio"]["status"], "done");
    ASSERT_EQ(rig.fake->requests.size(), 12U);
    EXPECT_NE(rig.fake->requests[6].speaker_id, old_presenter);
}

TEST(PodcastRender, RefusedWhenThereIsNoVoiceOrTheScriptIsNotReady) {
    Rig no_voice(nullptr, /*with_voice=*/false);
    const auto id = no_voice.make_ready();
    const auto r = no_voice.call(Method::Post, "/api/v1/podcasts/" + id + "/render");
    EXPECT_EQ(r.status, 503);
    EXPECT_EQ(json::parse(r.body)["error"]["code"], "voice_unavailable");
    EXPECT_EQ(no_voice.get(id)["audio"]["status"], "none");

    Rig hindi_missing;  // the fake engine speaks English only
    hindi_missing.llm->push_text(R"({"title":"x","language":"hi","turns":[]})");
    const auto posted = hindi_missing.call(Method::Post, "/api/v1/podcasts", R"({"notes":"x","language":"hi","minutes":1})");
    const auto hid = json::parse(posted.body)["id"].get<std::string>();
    (void)hindi_missing.wait(hid, "ready", false);  // fails: the script is empty
    EXPECT_EQ(hindi_missing.call(Method::Post, "/api/v1/podcasts/" + hid + "/render").status, 409);  // not ready

    Rig rig;
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/podcasts/pod_0000000000000000/render").status, 404);
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/podcasts/nope/render").status, 404);
}

TEST(PodcastRender, AVoiceFailureIsRecordedAndTheScriptIsKept) {
    Rig rig;
    const auto id = rig.make_ready();
    rig.fake->push_error(Error{ErrorCode::ProviderUnavailable, "voice engine crashed"});
    const auto done = rig.render_and_wait(id);
    EXPECT_EQ(done["audio"]["status"], "failed");
    EXPECT_EQ(done["audio"]["error"]["code"], "provider_unavailable");
    EXPECT_EQ(done["status"], "ready");
    EXPECT_NE(rig.events(id).find("event: podcast.failed"), std::string::npos);
    const auto retry = rig.render_and_wait(id);  // trying again works
    EXPECT_EQ(retry["audio"]["status"], "done");
}

TEST(PodcastRender, ASecondRenderWhileOneRunsIsRefusedEditsAndDeletesToo) {
    auto stuck = std::make_shared<StuckTts>();
    Rig rig(stuck);
    const auto id = rig.make_ready();
    ASSERT_EQ(rig.call(Method::Post, "/api/v1/podcasts/" + id + "/render").status, 202);
    for (int i = 0; i < 2000 && !stuck->started; ++i) std::this_thread::sleep_for(1ms);
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/podcasts/" + id + "/render").status, 409);
    EXPECT_EQ(rig.call(Method::Put, "/api/v1/podcasts/" + id + "/script", script().dump()).status, 409);
    EXPECT_EQ(rig.call(Method::Put, "/api/v1/podcasts/" + id + "/voices", R"({"presenter":"en-daniel","expert":"en-maya"})").status, 409);
    EXPECT_EQ(rig.call(Method::Delete, "/api/v1/podcasts/" + id).status, 409);

    ASSERT_EQ(rig.call(Method::Post, "/api/v1/podcasts/" + id + "/render/cancel").status, 202);
    const auto done = rig.wait(id, "cancelled", true);
    EXPECT_EQ(done["audio"]["status"], "cancelled");
    EXPECT_NE(rig.events(id).find("event: podcast.cancelled"), std::string::npos);
    EXPECT_EQ(rig.call(Method::Post, "/api/v1/podcasts/" + id + "/render/cancel").status, 409);  // nothing to cancel now
    EXPECT_EQ(rig.call(Method::Delete, "/api/v1/podcasts/" + id).status, 200);
}

TEST(PodcastRender, ATwoHostEpisodeUsesTwoVoices) {
    Rig rig;
    json two = {{"title", "Ohm's law"}, {"language", "en"}, {"turns", json::array()}};
    const std::vector<std::pair<const char*, const char*>> lines{
        {"presenter", "Welcome. Today we look at Ohm's law and what it tells us."},
        {"expert", "It says that voltage equals current times resistance for many materials."},
        {"presenter", "Can you give a small example with real numbers?"},
        {"expert", "Take a twelve volt battery and a six ohm resistor, and the current is two amps."},
        {"presenter", "That makes it very easy to picture, thank you."},
        {"expert", "Thank you for having me on the show today."},
        {"presenter", "Nice and clear. Remember voltage equals current times resistance."}};
    for (const auto& [who, text] : lines) two["turns"].push_back({{"speaker", who}, {"text", text}});
    rig.llm->push_text(two.dump());
    const auto id = json::parse(rig.call(Method::Post, "/api/v1/podcasts", R"({"notes":"Ohm.","minutes":1,"hosts":2})").body)["id"].get<std::string>();
    ASSERT_EQ(rig.wait(id, "ready", false)["status"], "ready");
    const auto done = rig.render_and_wait(id);
    ASSERT_EQ(done["audio"]["status"], "done");
    std::set<int> speakers;
    for (const auto& r : rig.fake->requests) speakers.insert(r.speaker_id);
    EXPECT_EQ(speakers.size(), 2U);
    EXPECT_FALSE(done["voices"].contains("student"));
}
