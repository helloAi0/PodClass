#include "services/lesson_audio.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "fakes/fake_tts_engine.hpp"

using namespace podclass;
using namespace podclass::services;

namespace {

Lesson sample_lesson() {
    Lesson l;
    l.title = "T";
    l.language = "en";
    l.level = "school";
    l.segments = {
        {SegmentKind::Introduction, "Intro", "Hello there."},
        {SegmentKind::EquationWalkthrough, "$$F = m a$$", "Force equals mass times acceleration."},
        {SegmentKind::Recap, "", "That is all."}};
    return l;
}

std::filesystem::path fresh_dir(const char* name) {
    auto d = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(d);
    return d;
}

}  // namespace

TEST(LessonAudio, WritesOneNamedWavPerSegmentAndSpeaksOnlySpokenText) {
    podclass::testing::FakeTtsEngine tts;
    const auto dir = fresh_dir("podclass_lesson_audio_ok");
    auto r = render_lesson_audio(sample_lesson(), tts, dir, {3, 1.2F}, {});
    ASSERT_TRUE(r.has_value());
    ASSERT_EQ(r->size(), 3U);
    EXPECT_EQ((*r)[0].file.filename().string(), "segment-01-introduction.wav");
    EXPECT_EQ((*r)[1].file.filename().string(), "segment-02-equation_walkthrough.wav");
    EXPECT_EQ((*r)[2].file.filename().string(), "segment-03-recap.wav");
    for (const auto& s : *r) {
        EXPECT_TRUE(std::filesystem::exists(s.file));
        EXPECT_GT(s.duration_seconds, 0.0);
    }
    ASSERT_EQ(tts.requests.size(), 3U);
    EXPECT_EQ(tts.requests[1].text, "Force equals mass times acceleration.");  // not "$$F = m a$$"
    EXPECT_EQ(tts.requests[1].speaker_id, 3);
    EXPECT_FLOAT_EQ(tts.requests[1].speed, 1.2F);
    EXPECT_EQ(tts.requests[0].language, "en");
    std::filesystem::remove_all(dir);
}

TEST(LessonAudio, StopsAtFirstEngineError) {
    podclass::testing::FakeTtsEngine tts;
    tts.push_error(Error{ErrorCode::ProviderUnavailable, "model missing"});
    const auto dir = fresh_dir("podclass_lesson_audio_err");
    auto r = render_lesson_audio(sample_lesson(), tts, dir, {}, {});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::ProviderUnavailable);
    EXPECT_EQ(tts.requests.size(), 1U);
    std::filesystem::remove_all(dir);
}

TEST(LessonAudio, CancelledTokenSynthesisesNothing) {
    podclass::testing::FakeTtsEngine tts;
    std::stop_source source;
    source.request_stop();
    auto r = render_lesson_audio(sample_lesson(), tts, fresh_dir("podclass_lesson_audio_c"), {},
                                 source.get_token());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
    EXPECT_TRUE(tts.requests.empty());
}

TEST(LessonAudio, EmptySpokenTextIsRejectedBeforeSynthesis) {
    podclass::testing::FakeTtsEngine tts;
    auto lesson = sample_lesson();
    lesson.segments[0].spoken_text.clear();
    auto r = render_lesson_audio(lesson, tts, fresh_dir("podclass_lesson_audio_e"), {}, {});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(tts.requests.empty());
}

TEST(LessonAudio, ManifestListsEverySegmentWithItsAudioFile) {
    podclass::testing::FakeTtsEngine tts;
    const auto dir = fresh_dir("podclass_lesson_manifest");
    const auto lesson = sample_lesson();
    auto audio = render_lesson_audio(lesson, tts, dir, {}, {});
    ASSERT_TRUE(audio.has_value());
    ASSERT_TRUE(write_manifest(lesson, *audio, dir).has_value());

    nlohmann::json doc;
    {
        std::ifstream in(dir /
                         "manifest.json");  // closed before remove_all (Windows locks open files)
        doc = nlohmann::json::parse(in);
    }
    EXPECT_EQ(doc["title"], "T");
    ASSERT_EQ(doc["segments"].size(), 3U);
    EXPECT_EQ(doc["segments"][1]["audio_file"], "segment-02-equation_walkthrough.wav");
    EXPECT_EQ(doc["segments"][1]["display_text"], "$$F = m a$$");
    EXPECT_GT(doc["segments"][2]["duration_seconds"].get<double>(), 0.0);
    EXPECT_EQ(write_manifest(lesson, {}, dir).error().code, ErrorCode::InvalidArgument);
    std::filesystem::remove_all(dir);
}
