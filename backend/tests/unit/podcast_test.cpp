#include <gtest/gtest.h>

#include <set>

#include "domain/podcast.hpp"
#include "domain/voice.hpp"
#include "services/podcast_validator.hpp"

using namespace podclass;
using namespace podclass::services;
using nlohmann::json;

namespace {

PodcastTurn turn(HostRole r, std::string text) { return {r, std::move(text)}; }

// A good 3-host English script.
PodcastScript good3() {
    using R = HostRole;
    return {"How a battery works",
            "en",
            {turn(R::Presenter, "Welcome to the show. Today we are asking how a battery stores energy."),
             turn(R::Student, "I always wondered what is actually inside one."),
             turn(R::Expert, "Inside there are two different metals sitting in a chemical bath that lets charge move."),
             turn(R::Student, "So the metals are the ingredients?"),
             turn(R::Expert, "Exactly, and when you connect a wire the electrons travel through it as current."),
             turn(R::Presenter, "So to sum up, a battery turns chemical energy into electric current. Thanks for listening.")}};
}

PodcastScript good2() {
    using R = HostRole;
    return {"Ohm's law", "en",
            {turn(R::Presenter, "Welcome. Today we look at Ohm's law and what it tells us."),
             turn(R::Expert, "It says that voltage equals current times resistance for many materials."),
             turn(R::Presenter, "Can you give a small example with real numbers?"),
             turn(R::Expert, "Take a twelve volt battery and a six ohm resistor, and the current is two amps."),
             turn(R::Presenter, "That makes it very easy to picture, thank you."),
             turn(R::Expert, "Thank you for having me on the show today."),
             turn(R::Presenter, "Nice and clear. Remember voltage equals current times resistance.")}};
}

bool mentions(const std::vector<std::string>& problems, std::string_view part) {
    for (const auto& p : problems) {
        if (p.find(part) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST(Podcast, RoleIdsRoundTripAndHostCountsAreTwoOrThree) {
    for (const auto r : {HostRole::Presenter, HostRole::Expert, HostRole::Student}) EXPECT_EQ(host_role_from_id(to_id(r)), r);
    EXPECT_FALSE(host_role_from_id("narrator"));
    EXPECT_EQ(hosts_for(2).size(), 2U);
    EXPECT_EQ(hosts_for(3).size(), 3U);
    EXPECT_TRUE(hosts_for(1).empty());
    EXPECT_TRUE(hosts_for(4).empty());
    EXPECT_EQ(count_words("  one two\nthree  "), 3U);
    EXPECT_EQ(count_words(""), 0U);
}

TEST(PodcastVoices, ThreeHostsGetThreeDifferentEnglishVoicesByDefault) {
    auto v = assign_host_voices("en", 3);
    ASSERT_TRUE(v) << v.error().message;
    EXPECT_EQ(std::set<std::string>({v->presenter, v->expert, v->student}).size(), 3U);
    for (const auto& id : {v->presenter, v->expert, v->student}) EXPECT_TRUE(VoiceLibrary::speaks(*VoiceLibrary::find(id), "en"));
}

TEST(PodcastVoices, TwoHostsLeaveTheStudentUnset) {
    auto v = assign_host_voices("hi", 2);
    ASSERT_TRUE(v);
    EXPECT_NE(v->presenter, v->expert);
    EXPECT_TRUE(v->student.empty());
    EXPECT_TRUE(VoiceLibrary::speaks(*VoiceLibrary::find(v->expert), "hi"));
}

TEST(PodcastVoices, ChosenVoicesAreUsedAndTheRestAvoidThem) {
    HostVoices ask;
    ask.presenter = "en-daniel";  // normally the expert's voice
    auto v = assign_host_voices("en", 3, ask);
    ASSERT_TRUE(v) << v.error().message;
    EXPECT_EQ(v->presenter, "en-daniel");
    EXPECT_EQ(std::set<std::string>({v->presenter, v->expert, v->student}).size(), 3U);
}

TEST(PodcastVoices, BadChoicesAreRefusedWithAPlainMessage) {
    HostVoices dup;
    dup.presenter = "en-maya";
    dup.expert = "en-maya";
    EXPECT_FALSE(assign_host_voices("en", 2, dup));
    HostVoices wrong;
    wrong.expert = "hi-ravi";
    EXPECT_FALSE(assign_host_voices("en", 2, wrong));
    HostVoices unknown;
    unknown.presenter = "nobody";
    EXPECT_FALSE(assign_host_voices("en", 2, unknown));
    EXPECT_FALSE(assign_host_voices("en", 4));
    EXPECT_FALSE(assign_host_voices("hinglish", 2));
    // a third voice that is ignored for 2-host episodes cannot cause a clash
    HostVoices extra;
    extra.student = "en-maya";
    EXPECT_TRUE(assign_host_voices("en", 2, extra));
}

TEST(PodcastVoices, ThereAreEnoughVoicesForThreeHostsInEveryLanguage) {
    for (const char* lang : {"en", "hi"}) {
        auto v = assign_host_voices(lang, 3);
        ASSERT_TRUE(v) << lang;
        EXPECT_EQ(std::set<std::string>({v->presenter, v->expert, v->student}).size(), 3U) << lang;
    }
}

TEST(PodcastScript, AGoodScriptHasNoProblems) {
    EXPECT_TRUE(find_script_problems(good3(), 3).empty());
    { auto p = find_script_problems(good2(), 2); for (auto& x : p) ADD_FAILURE() << x; }
    EXPECT_EQ(speakers_in(good3()).size(), 3U);
    EXPECT_GT(total_words(good3()), 40U);
}

TEST(PodcastScript, RolesThatAreNotInTheEpisodeAreRejected) {
    EXPECT_TRUE(mentions(find_script_problems(good3(), 2), "not in this episode"));
}

TEST(PodcastScript, ThePresenterOpensAndCloses) {
    auto s = good3();
    std::swap(s.turns.front(), s.turns[1]);
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "presenter must speak first"));
    s = good3();
    s.turns.back().speaker = HostRole::Expert;
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "speak last"));
}

TEST(PodcastScript, EveryHostSpeaksTwiceAndNobodyTwiceInARow) {
    auto s = good3();
    s.turns[1].speaker = HostRole::Expert;  // the student is left with one turn and the expert speaks twice in a row
    const auto problems = find_script_problems(s, 3);
    EXPECT_TRUE(mentions(problems, "Curious student must speak at least twice"));
    EXPECT_TRUE(mentions(problems, "same speaker as the turn before"));
}

TEST(PodcastScript, OnlySpokenWordsAreAllowed) {
    for (const char* bad : {"The energy is $$E = mc^2$$ as you know.", "See https://example.com for details on this topic.",
                            "This is **really important** to remember.", "(laughs) That is a fair point to make.",
                            "Well [pause] let me think about that.", "Use ```code``` to print the answer.", "Then *sighs* we continue with the topic."}) {
        auto s = good3();
        s.turns[2].text = bad;
        EXPECT_TRUE(mentions(find_script_problems(s, 3), "markup, a link, an equation or a stage direction")) << bad;
    }
    auto ok = good3();
    ok.turns[2].text = "The speed (in metres per second) is distance divided by time, which is why it changes.";
    EXPECT_TRUE(find_script_problems(ok, 3).empty());
}

TEST(PodcastScript, NoFillerRepeatsOrEmptyTurns) {
    auto s = good3();
    s.turns[4].text = s.turns[2].text;
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "repeats an earlier turn"));
    s = good3();
    s.turns[2].text = "Yes.";  // an expert turn that short is filler
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "too short"));
    s = good3();
    s.turns[1].text = "Really?";  // a short reaction by the student is natural
    EXPECT_TRUE(find_script_problems(s, 3).empty());
    s.turns[3].text = "  ";
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "is empty"));
}

TEST(PodcastScript, SizeLimitsAndLanguage) {
    PodcastLimits lim;
    lim.max_total_words = 20;
    EXPECT_TRUE(mentions(find_script_problems(good3(), 3, lim), "longer than 20 words"));
    auto s = good3();
    s.turns.resize(3);
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "at least 6 turns"));
    s = good3();
    s.turns[2].text = std::string(1000, 'a');
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "too long"));
    s = good3();
    s.language = "hi";  // English words in a script that claims to be Hindi
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "Devanagari"));
    s = good3();
    s.language = "fr";
    EXPECT_TRUE(mentions(find_script_problems(s, 3), "language must be"));
}

TEST(PodcastScript, AHindiScriptPassesAndAnEnglishOneFailsAsHindi) {
    using R = HostRole;
    PodcastScript hi{"बैटरी कैसे काम करती है",
                     "hi",
                     {turn(R::Presenter, "नमस्ते, आज हम जानेंगे कि बैटरी ऊर्जा को कैसे जमा करती है।"),
                      turn(R::Expert, "बैटरी के अंदर दो अलग धातुएँ होती हैं जो रासायनिक घोल में रखी जाती हैं।"),
                      turn(R::Presenter, "क्या आप इसे किसी आसान उदाहरण से समझा सकते हैं?"),
                      turn(R::Expert, "जब हम तार जोड़ते हैं तो इलेक्ट्रॉन बहने लगते हैं और यही करंट है।"),
                      turn(R::Presenter, "यह तो बहुत आसान निकला, बताने के लिए शुक्रिया।"),
                      turn(R::Expert, "बिल्कुल सही, सुनने के लिए धन्यवाद।"),
                      turn(R::Presenter, "समझ गया, तो बैटरी रासायनिक ऊर्जा को बिजली में बदलती है।")}};
    { auto p = find_script_problems(hi, 2); for (auto& x : p) ADD_FAILURE() << x; }
}

TEST(PodcastScript, JsonRoundTripAndShapeErrors) {
    const auto s = good3();
    auto back = script_from_json(script_to_json(s));
    ASSERT_TRUE(back);
    EXPECT_EQ(back->turns.size(), s.turns.size());
    EXPECT_EQ(back->turns[2].speaker, HostRole::Expert);
    for (const json& bad : {json::array(), json{{"title", 1}}, json{{"title", "t"}, {"language", "en"}},
                            json{{"title", "t"}, {"language", "en"}, {"turns", {json{{"speaker", "dj"}, {"text", "hi"}}}}},
                            json{{"title", "t"}, {"language", "en"}, {"turns", {json{{"speaker", "expert"}}}}}}) {
        auto r = script_from_json(bad);
        ASSERT_FALSE(r) << bad.dump();
        EXPECT_EQ(r.error().code, ErrorCode::ParseError);
    }
}

TEST(PodcastScript, ParseScriptChecksEverythingAndNamesTheProblems) {
    EXPECT_TRUE(parse_script(script_to_json(good3()).dump(), 3, "en"));
    EXPECT_FALSE(parse_script("not json", 3, "en"));
    EXPECT_FALSE(parse_script(script_to_json(good3()).dump(), 3, "hi"));  // asked for Hindi, got English
    auto bad = good3();
    bad.turns.front().speaker = HostRole::Expert;
    auto r = parse_script(script_to_json(bad).dump(), 3, "en");
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("presenter must speak first"), std::string::npos);
}

TEST(PodcastScript, TheSchemaForTheModelListsOnlyTheEpisodesRoles) {
    const auto two = podcast_schema_for_llm(2);
    EXPECT_EQ(two["properties"]["turns"]["items"]["properties"]["speaker"]["enum"], (json{"presenter", "expert"}));
    const auto three = podcast_schema_for_llm(3);
    EXPECT_EQ(three["properties"]["turns"]["items"]["properties"]["speaker"]["enum"].size(), 3U);
    EXPECT_EQ(three.dump().find("maxLength"), std::string::npos);
}
