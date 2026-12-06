#include "services/lesson_validator.hpp"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>
#include <string>

namespace {

using nlohmann::json;
using podclass::ErrorCode;
using podclass::SegmentKind;
using podclass::services::find_lesson_problems;
using podclass::services::lesson_schema_for_llm;
using podclass::services::parse_lesson;

json valid_lesson() {
    return json::parse(R"({
      "title": "Newton's Second Law",
      "language": "en",
      "level": "undergraduate",
      "segments": [
        {"kind": "introduction", "display_text": "Force, mass and acceleration",
         "spoken_text": "Today we look at how force, mass and acceleration are connected."},
        {"kind": "equation_walkthrough", "display_text": "$$F = m a$$",
         "spoken_text": "Force equals mass times acceleration."},
        {"kind": "worked_example", "display_text": "$$F = 2 \\times 3 = 6\\,N$$",
         "spoken_text": "A two kilogram cart accelerating at three metres per second squared needs six newtons."},
        {"kind": "recap", "display_text": "F = ma",
         "spoken_text": "So, more mass or more acceleration means more force."}
      ]
    })");
}

bool mentions(const std::vector<std::string>& problems, const std::string& text) {
    for (const auto& p : problems) {
        if (p.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

TEST(LessonValidator, AcceptsAValidLesson) {
    EXPECT_TRUE(find_lesson_problems(valid_lesson()).empty());
    const auto lesson = parse_lesson(valid_lesson().dump());
    ASSERT_TRUE(lesson) << lesson.error().message;
    EXPECT_EQ(lesson->title, "Newton's Second Law");
    ASSERT_EQ(lesson->segments.size(), 4U);
    EXPECT_EQ(lesson->segments[1].kind, SegmentKind::EquationWalkthrough);
    EXPECT_EQ(lesson->segments[1].display_text, "$$F = m a$$");  // LaTeX allowed on screen
}

TEST(LessonValidator, RoundTripsThroughToJson) {
    const auto lesson = parse_lesson(valid_lesson().dump());
    ASSERT_TRUE(lesson);
    EXPECT_EQ(podclass::to_json(*lesson), valid_lesson());
}

TEST(LessonValidator, RejectsNonJson) {
    const auto r = parse_lesson("Sure! Here is your lesson: ...");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ParseError);
}

TEST(LessonValidator, ReportsMissingFields) {
    json l = valid_lesson();
    l.erase("title");
    l["segments"][0].erase("spoken_text");
    const auto problems = find_lesson_problems(l);
    EXPECT_FALSE(problems.empty());
    EXPECT_TRUE(mentions(problems, "title"));
}

TEST(LessonValidator, RejectsUnknownKindLanguageAndExtraFields) {
    json l = valid_lesson();
    l["segments"][1]["kind"] = "joke";
    EXPECT_FALSE(find_lesson_problems(l).empty());

    l = valid_lesson();
    l["language"] = "fr";
    EXPECT_FALSE(find_lesson_problems(l).empty());

    l = valid_lesson();
    l["segments"][0]["audio_url"] = "http://evil.example";  // additionalProperties: false
    EXPECT_FALSE(find_lesson_problems(l).empty());
}

TEST(LessonValidator, EnforcesSegmentCountLimits) {
    json l = valid_lesson();
    l["segments"] = json::array({l["segments"][0], l["segments"][3]});  // 2 < minItems 3
    EXPECT_FALSE(find_lesson_problems(l).empty());

    l = valid_lesson();
    while (l["segments"].size() < 13) {
        l["segments"].push_back(l["segments"][1]);  // 13 > maxItems 12
    }
    EXPECT_FALSE(find_lesson_problems(l).empty());
}

TEST(LessonValidator, RejectsLatexAndCodeInSpokenText) {
    for (const char* bad :
         {"Force is $F = ma$.", "It is \\frac{a}{b}.", "x^{2} grows", "Run ```print(1)```"}) {
        json l = valid_lesson();
        l["segments"][1]["spoken_text"] = bad;
        const auto problems = find_lesson_problems(l);
        EXPECT_TRUE(mentions(problems, "segment 2 spoken_text")) << bad;
    }
}

TEST(LessonValidator, RequiresIntroductionFirstAndARecap) {
    json l = valid_lesson();
    std::swap(l["segments"][0], l["segments"][1]);
    EXPECT_TRUE(mentions(find_lesson_problems(l), "first segment"));

    l = valid_lesson();
    l["segments"][3]["kind"] = "worked_example";
    EXPECT_TRUE(mentions(find_lesson_problems(l), "recap"));
}

TEST(LessonValidator, AcceptsHindiSpokenText) {
    json l = valid_lesson();
    l["language"] = "hi";
    // "Force equals mass times acceleration." in Hindi (Devanagari).
    l["segments"][1]["spoken_text"] =
        "\xE0\xA4\xAC\xE0\xA4\xB2 \xE0\xA4\xAC\xE0\xA4\xB0\xE0\xA4\xBE\xE0\xA4\xAC\xE0\xA4\xB0 "
        "\xE0\xA4\xB9\xE0\xA5\x88\xE0\xA5\xA4";
    EXPECT_TRUE(find_lesson_problems(l).empty());
}

TEST(LessonValidator, ProblemListIsCapped) {
    json l = valid_lesson();
    for (auto& s : l["segments"]) {
        s["spoken_text"] = "$x$";
    }
    EXPECT_LE(find_lesson_problems(l, 2).size(), 2U);
}

TEST(LessonSchemaForLlm, KeepsStructureButDropsStrictKeywords) {
    const json s = lesson_schema_for_llm();
    EXPECT_FALSE(s.contains("$schema"));
    EXPECT_FALSE(s.contains("additionalProperties"));
    EXPECT_FALSE(s["properties"]["title"].contains("maxLength"));
    EXPECT_EQ(s["properties"]["segments"]["maxItems"], 12);
    EXPECT_EQ(s["properties"]["segments"]["items"]["properties"]["kind"]["enum"].size(), 8U);
    EXPECT_EQ(s["required"].size(), 4U);
}

}  // namespace
