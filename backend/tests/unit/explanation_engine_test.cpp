#include "fakes/sample_lesson.hpp"
#include "services/explanation_engine.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "fakes/fake_llm_provider.hpp"

namespace {

using podclass::Error;
using podclass::ErrorCode;
using podclass::services::ExplanationEngine;
using podclass::services::LessonOptions;
using podclass::testing::FakeLlmProvider;

constexpr const char* kValidLesson = R"({
  "title": "Ohm's Law", "language": "en", "level": "undergraduate",
  "segments": [
    {"kind": "introduction", "display_text": "V, I, R", "spoken_text": "Let's meet voltage, current and resistance."},
    {"kind": "equation_walkthrough", "display_text": "$$V = I R$$", "spoken_text": "Voltage equals current times resistance."},
    {"kind": "recap", "display_text": "V = IR", "spoken_text": "Double the resistance and the current halves."}
  ]})";

// Same lesson, but with LaTeX in spoken_text: fails the teaching rules.
constexpr const char* kLatexInSpeech = R"({
  "title": "Ohm's Law", "language": "en", "level": "undergraduate",
  "segments": [
    {"kind": "introduction", "display_text": "V, I, R", "spoken_text": "Let's meet voltage, current and resistance."},
    {"kind": "equation_walkthrough", "display_text": "$$V = I R$$", "spoken_text": "$V = IR$"},
    {"kind": "recap", "display_text": "V = IR", "spoken_text": "Double the resistance and the current halves."}
  ]})";

struct EngineFixture : ::testing::Test {
    std::shared_ptr<FakeLlmProvider> llm = std::make_shared<FakeLlmProvider>();
    ExplanationEngine engine{llm};
    LessonOptions options;
};

TEST_F(EngineFixture, ValidFirstAnswerNeedsOneCall) {
    llm->push_text(kValidLesson);
    const auto r = engine.generate("V = IR relates voltage, current and resistance.", options, {});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->attempts, 1);
    EXPECT_EQ(r->lesson.title, "Ohm's Law");
    EXPECT_EQ(r->lesson.segments.size(), 3U);
    EXPECT_EQ(r->input_tokens, 100);
    ASSERT_EQ(llm->requests.size(), 1U);

    const auto& req = llm->requests[0];
    EXPECT_EQ(req.user_content.find("<source_material>"), 0U);
    ASSERT_TRUE(req.response_schema.has_value());
    EXPECT_FALSE(req.response_schema->contains("additionalProperties"));
}

TEST_F(EngineFixture, InvalidAnswerIsRepairedOnce) {
    llm->push_text(kLatexInSpeech);
    llm->push_text(kValidLesson);
    const auto r = engine.generate("Ohm's law notes", options, {});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->attempts, 2);
    EXPECT_EQ(r->input_tokens, 200);  // summed over both calls
    ASSERT_EQ(llm->requests.size(), 2U);
    const auto& repair = llm->requests[1].user_content;
    EXPECT_NE(repair.find("<previous_answer>"), std::string::npos);
    EXPECT_NE(repair.find("segment 2 spoken_text contains '$'"), std::string::npos);
}

// A Hindi lesson that comes back in English is sent back once with a plain-sentence reason.
TEST_F(EngineFixture, AWrongLanguageAnswerIsRepairedOnceAndTheReasonIsSent) {
    options.language = "hi";
    llm->push_text(podclass::testing::valid_lesson_json("en"));  // English text, claims English
    llm->push_text(podclass::testing::valid_lesson_json("hi"));
    const auto r = engine.generate("Ohm ke niyam ke notes", options, {});
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->attempts, 2);
    EXPECT_EQ(r->lesson.language, "hi");
    const auto& repair = llm->requests.at(1).user_content;
    EXPECT_NE(repair.find("Devanagari"), std::string::npos);
    EXPECT_NE(repair.find("\"language\" must be \"hi\""), std::string::npos);
}

TEST_F(EngineFixture, StillTheWrongLanguageAfterTheRepairFailsInsteadOfBeingSpokenWrongly) {
    options.language = "hinglish";
    llm->push_text(podclass::testing::valid_lesson_json("en"));
    llm->push_text(podclass::testing::valid_lesson_json("en"));
    const auto r = engine.generate("notes", options, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ParseError);
    EXPECT_NE(r.error().message.find("requested language"), std::string::npos);
}

TEST_F(EngineFixture, HindiAndHinglishLessonsInTheRightScriptsNeedOneCall) {
    for (const char* lang : {"hi", "hinglish"}) {
        options.language = lang;
        llm->push_text(podclass::testing::valid_lesson_json(lang));
        const auto r = engine.generate("notes", options, {});
        ASSERT_TRUE(r) << lang << ": " << r.error().message;
        EXPECT_EQ(r->attempts, 1) << lang;
    }
}

TEST_F(EngineFixture, NonJsonAnswerIsAlsoRepaired) {
    llm->push_text("Sure, here's a lesson about Ohm's law!");
    llm->push_text(kValidLesson);
    const auto r = engine.generate("Ohm's law notes", options, {});
    ASSERT_TRUE(r);
    EXPECT_NE(llm->requests[1].user_content.find("not valid JSON"), std::string::npos);
}

TEST_F(EngineFixture, GivesUpAfterOneRepair) {
    llm->push_text(kLatexInSpeech);
    llm->push_text(kLatexInSpeech);
    const auto r = engine.generate("Ohm's law notes", options, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ParseError);
    EXPECT_NE(r.error().message.find("after one repair attempt"), std::string::npos);
    EXPECT_EQ(llm->requests.size(), 2U);  // never a third call
}

TEST_F(EngineFixture, EmptyNotesMakeNoCall) {
    const auto r = engine.generate("   \n\t ", options, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(llm->requests.empty());
}

TEST_F(EngineFixture, TooLongNotesMakeNoCall) {
    const std::string notes(podclass::services::kMaxSourceCharacters + 1, 'a');
    const auto r = engine.generate(notes, options, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
    EXPECT_NE(r.error().message.find("20000"), std::string::npos);
    EXPECT_TRUE(llm->requests.empty());
}

TEST_F(EngineFixture, LimitCountsCharactersNotBytes) {
    // 7,000 Devanagari letters = 21,000 bytes but only 7,000 characters: allowed.
    std::string notes;
    for (int i = 0; i < 7000; ++i) {
        notes += "\xE0\xA4\xAC";
    }
    llm->push_text(kValidLesson);
    EXPECT_TRUE(engine.generate(notes, options, {}));
}

TEST_F(EngineFixture, BadOptionsMakeNoCall) {
    options.language = "fr";
    EXPECT_EQ(engine.generate("notes", options, {}).error().code, ErrorCode::InvalidArgument);
    options.language = "en";
    options.level = "phd";
    EXPECT_EQ(engine.generate("notes", options, {}).error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(llm->requests.empty());
}

TEST_F(EngineFixture, ProviderErrorsPassThroughWithoutRepair) {
    llm->push_error(Error{ErrorCode::RateLimited, "429"});
    const auto r = engine.generate("notes", options, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::RateLimited);
    EXPECT_EQ(llm->requests.size(), 1U);
}

TEST_F(EngineFixture, CancelledTokenStopsTheWork) {
    std::stop_source source;
    source.request_stop();
    const auto r = engine.generate("notes", options, source.get_token());
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
}

}  // namespace
