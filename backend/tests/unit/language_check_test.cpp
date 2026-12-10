#include "services/language_check.hpp"

#include <gtest/gtest.h>

#include "fakes/sample_lesson.hpp"
#include "services/lesson_prompt.hpp"
#include "services/lesson_validator.hpp"

using namespace podclass;
using namespace podclass::services;

namespace {
const char* kHindi = "आज हम देखेंगे कि वोल्टेज और प्रतिरोध आपस में कैसे जुड़े हैं।";
const char* kRomanHindi = "aaj hum dekhenge ki voltage aur pratirodh aapas mein kaise jude hain";
const char* kEnglish = "Today we will see how voltage and resistance are connected.";
}  // namespace

TEST(ScriptCounts, CountsLettersByScriptAndSkipsMathCodeDigitsAndDandas) {
    const auto c = count_scripts("ओम का नियम। 123 $$V = I R$$ ```print(x)``` law");
    EXPECT_EQ(c.latin, 3U);  // only "law": the equation and the code are skipped
    EXPECT_GE(c.devanagari, 8U);
    const auto none = count_scripts("1234 । ॥ $$x$$");
    EXPECT_EQ(none.devanagari + none.latin, 0U);
    EXPECT_EQ(count_scripts("résumé naïve").latin, 11U);  // accented Latin letters count
}

TEST(ScriptCounts, AnUnclosedEquationHidesTheRestInsteadOfCounting) {
    EXPECT_EQ(count_scripts("hello $$ x = y and more text").latin, 5U);
}

TEST(DevanagariShare, TooLittleTextCannotBeJudged) {
    EXPECT_LT(devanagari_share("Recap"), 0.0);
    EXPECT_LT(devanagari_share("$$V = I R$$"), 0.0);
    EXPECT_NEAR(devanagari_share(kHindi), 1.0, 0.05);
    EXPECT_NEAR(devanagari_share(kEnglish), 0.0, 1e-9);
}

TEST(SpokenTextFitsLanguage, HindiAndHinglishAreSpokenInDevanagariEnglishIsNot) {
    for (const char* lang : {"hi", "hinglish"}) {
        EXPECT_TRUE(spoken_text_fits_language(kHindi, lang)) << lang;
        EXPECT_FALSE(spoken_text_fits_language(kRomanHindi, lang)) << lang;  // the voice would read it as English
        EXPECT_FALSE(spoken_text_fits_language(kEnglish, lang)) << lang;
    }
    EXPECT_TRUE(spoken_text_fits_language(kEnglish, "en"));
    EXPECT_FALSE(spoken_text_fits_language(kHindi, "en"));
    // English technical terms inside Hindi are fine
    EXPECT_TRUE(spoken_text_fits_language("आज हम voltage और current का संबंध समझेंगे, यानी ओम का नियम।", "hi"));
    EXPECT_TRUE(spoken_text_fits_language("ok", "hi"));  // too short to judge
}

TEST(LanguageProblems, TheSampleLessonsPassInTheirOwnLanguageAndFailInOthers) {
    for (const char* lang : {"en", "hi", "hinglish"}) {
        const auto lesson = parse_lesson(podclass::testing::valid_lesson_json(lang));
        ASSERT_TRUE(lesson.has_value()) << lang << ": " << lesson.error().message;
        EXPECT_TRUE(find_language_problems(*lesson, lang).empty()) << lang;
    }
    const auto english = parse_lesson(podclass::testing::valid_lesson_json("en")).value();
    const auto hindi = parse_lesson(podclass::testing::valid_lesson_json("hi")).value();
    EXPECT_FALSE(find_language_problems(english, "hi").empty());
    EXPECT_FALSE(find_language_problems(hindi, "en").empty());
    EXPECT_FALSE(find_language_problems(hindi, "hinglish").empty());  // Devanagari display is not Hinglish
}

TEST(LanguageProblems, HinglishDisplayMustBeLatinAndTheClaimedLanguageMustMatch) {
    auto lesson = parse_lesson(podclass::testing::valid_lesson_json("hinglish")).value();
    lesson.segments[0].display_text = "ओम का नियम: वोल्टेज, धारा और प्रतिरोध का संबंध";
    const auto problems = find_language_problems(lesson, "hinglish");
    ASSERT_EQ(problems.size(), 1U);
    EXPECT_NE(problems[0].find("segment 1"), std::string::npos);
    EXPECT_NE(problems[0].find("Latin"), std::string::npos);

    lesson.language = "en";
    EXPECT_FALSE(find_language_problems(lesson, "hinglish").empty());
}

TEST(LanguageProblems, MessagesAreShortSentencesForTheRepairRequest) {
    const auto english = parse_lesson(podclass::testing::valid_lesson_json("en")).value();
    const auto problems = find_language_problems(english, "hi");
    ASSERT_FALSE(problems.empty());
    EXPECT_LE(problems.size(), 6U);
    for (const auto& p : problems) EXPECT_LT(p.size(), 300U);
}

TEST(LessonPrompt, EachLanguageGetsItsOwnRule) {
    LessonOptions o;
    o.language = "en";
    EXPECT_NE(build_system_instruction(o).find("display_text in English"), std::string::npos);
    o.language = "hi";
    const auto hi = build_system_instruction(o);
    EXPECT_NE(hi.find("Devanagari"), std::string::npos);
    EXPECT_EQ(hi.find("display_text in English"), std::string::npos);
    o.language = "hinglish";
    const auto hing = build_system_instruction(o);
    EXPECT_NE(hing.find("Latin letters"), std::string::npos);
    EXPECT_NE(hing.find("Devanagari"), std::string::npos);
    EXPECT_NE(hing.find("read them as English"), std::string::npos);
}
