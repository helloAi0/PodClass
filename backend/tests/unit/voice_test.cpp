#include "domain/voice.hpp"

#include <gtest/gtest.h>

#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "api/voice_routes.hpp"

using namespace podclass;

namespace {

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

}  // namespace

TEST(VoiceLibrary, IdsAndSpeakersAreUniqueAndLanguagesKnown) {
    std::set<std::string> ids;
    std::set<int> speakers;
    for (const auto& v : VoiceLibrary::all()) {
        EXPECT_TRUE(ids.insert(std::string(v.id)).second) << "duplicate id " << v.id;
        EXPECT_TRUE(speakers.insert(v.speaker_id).second) << "speaker used twice: " << v.speaker_id;
        EXPECT_TRUE(v.language == "en" || v.language == "hi") << v.id;
        EXPECT_GE(v.speaker_id, 0);
        EXPECT_LT(v.speaker_id, kVoiceEngineSpeakers);
        EXPECT_GE(v.default_speed, 0.5F);
        EXPECT_LE(v.default_speed, 2.0F);
        EXPECT_FALSE(v.name.empty());
        EXPECT_FALSE(v.description.empty());
        EXPECT_EQ(v.engine, kVoiceEngine);
        for (const char c : v.id) {
            EXPECT_TRUE((c >= 'a' && c <= 'z') || c == '-') << "voice ids are lower-case words: " << v.id;
        }
    }
}

// Pinned to what the model's own metadata said (speaker_names, 9 Dec 2026). If someone edits a number,
// this fails and they must look at the model again.
TEST(VoiceLibrary, SpeakerNumbersMatchTheModelTable) {
    struct Expect {
        const char* id;
        int speaker;
        const char* model_name;
    };
    for (const auto& e : {Expect{"en-maya", 3, "af_heart"}, Expect{"en-daniel", 24, "bm_daniel"},
                          Expect{"hi-asha", 31, "hf_alpha"}, Expect{"hi-meera", 32, "hf_beta"},
                          Expect{"hi-ravi", 33, "hm_omega"}, Expect{"hi-kabir", 34, "hm_psi"}}) {
        const auto* v = VoiceLibrary::find(e.id);
        ASSERT_NE(v, nullptr) << e.id;
        EXPECT_EQ(v->speaker_id, e.speaker);
        EXPECT_EQ(v->speaker_name, e.model_name);
    }
}

TEST(VoiceLibrary, HinglishIsSpokenByHindiVoicesAndEveryLanguageHasADefault) {
    EXPECT_EQ(VoiceLibrary::speech_language("hinglish"), "hi");
    EXPECT_EQ(VoiceLibrary::speech_language("en"), "en");
    ASSERT_NE(VoiceLibrary::default_for("en"), nullptr);
    ASSERT_NE(VoiceLibrary::default_for("hi"), nullptr);
    EXPECT_EQ(VoiceLibrary::default_for("hinglish")->language, "hi");
    EXPECT_EQ(VoiceLibrary::default_for("fr"), nullptr);
    EXPECT_TRUE(VoiceLibrary::speaks(*VoiceLibrary::find("hi-ravi"), "hinglish"));
    EXPECT_FALSE(VoiceLibrary::speaks(*VoiceLibrary::find("hi-ravi"), "en"));
    EXPECT_EQ(VoiceLibrary::find("nobody"), nullptr);
}

// Acceptance criterion: every voice has a licence entry, and none is named after a real person.
TEST(VoiceLibrary, EveryVoiceHasALicenceRowInTheInventory) {
    const auto inventory = read_file(std::string(PODCLASS_REPO_DIR) + "/LICENCE_INVENTORY.md");
    ASSERT_FALSE(inventory.empty()) << "LICENCE_INVENTORY.md not found next to the backend";
    for (const auto& v : VoiceLibrary::all()) {
        EXPECT_TRUE(contains(inventory, "`" + std::string(v.id) + "`")) << v.id << " has no row";
        EXPECT_TRUE(contains(inventory, "`" + std::string(v.speaker_name) + "`")) << v.speaker_name;
        EXPECT_TRUE(contains(inventory, "`" + std::string(v.licence_id) + "`")) << v.licence_id;
    }
}

TEST(VoiceLibrary, DescriptionsNeverClaimToImitateAnyone) {
    for (const auto& v : VoiceLibrary::all()) {
        std::string text = std::string(v.name) + " " + std::string(v.description);
        for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const char* banned : {"sounds like", "imitat", "clone", "impersonat", "voice of", "celebrity"}) {
            EXPECT_FALSE(contains(text, banned)) << v.id << ": " << banned;
        }
    }
}

TEST(VoiceRoutes, ListsEveryVoiceWithoutInternals) {
    api::Router router;
    api::register_voice_routes(router, [](const std::string& lang) { return lang == "en"; });
    const auto found = router.find(api::Method::Get, "/api/v1/voices");
    ASSERT_EQ(found.kind, api::Lookup::Kind::Found);
    const auto reply = found.route->handler(api::ApiRequest{});
    EXPECT_EQ(reply.status, 200);
    const auto body = nlohmann::json::parse(reply.body);
    ASSERT_EQ(body["voices"].size(), VoiceLibrary::all().size());
    for (const auto& v : body["voices"]) {
        EXPECT_EQ(v["available"].get<bool>(), v["language"] == "en") << v["id"];
        EXPECT_FALSE(v.contains("speaker_id"));  // engine internals stay inside
        EXPECT_FALSE(v.contains("licence_id"));
    }
    EXPECT_EQ(body["default_voice"]["en"], "en-maya");
    EXPECT_EQ(body["default_voice"]["hi"], "hi-asha");
    bool no_store = false;
    for (const auto& [k, val] : reply.headers) no_store = no_store || (k == "Cache-Control" && val == "no-store");
    EXPECT_TRUE(no_store);
}
