#include "audio/episode.hpp"

#include <gtest/gtest.h>

#include "audio/wav_writer.hpp"

using namespace podclass;
using namespace podclass::audio;

namespace {
Pcm16 tone(int rate, std::size_t n, std::int16_t v) { return {rate, std::vector<std::int16_t>(n, v)}; }
}  // namespace

TEST(Episode, WavRoundTripsExactly) {
    Pcm16 in{24000, {0, 1, -1, 32767, -32768, 1234}};
    auto bytes = encode_pcm16_wav(in);
    ASSERT_TRUE(bytes);
    EXPECT_EQ(bytes->size(), 44U + 12U);
    auto back = parse_pcm16_wav(*bytes);
    ASSERT_TRUE(back);
    EXPECT_EQ(back->sample_rate, 24000);
    EXPECT_EQ(back->samples, in.samples);
}

TEST(Episode, ReadsWhatTheLessonWriterWrites) {
    AudioClip clip;
    clip.sample_rate = 24000;
    clip.samples = {0.0F, 0.5F, -0.5F, 1.0F};
    auto bytes = encode_wav_pcm16(clip);
    ASSERT_TRUE(bytes);
    auto pcm = parse_pcm16_wav(*bytes);
    ASSERT_TRUE(pcm);
    ASSERT_EQ(pcm->samples.size(), 4U);
    EXPECT_EQ(pcm->samples[3], 32767);
}

TEST(Episode, RejectsDamagedOrUnsupportedFiles) {
    auto good = encode_pcm16_wav(tone(24000, 100, 5));
    ASSERT_TRUE(good);
    EXPECT_FALSE(parse_pcm16_wav({}));
    EXPECT_FALSE(parse_pcm16_wav(std::span<const std::uint8_t>(good->data(), 30)));
    auto truncated = *good;
    truncated.resize(60);  // data chunk claims more than is there
    EXPECT_FALSE(parse_pcm16_wav(truncated));
    auto stereo = *good;
    stereo[22] = 2;
    EXPECT_FALSE(parse_pcm16_wav(stereo));
    auto eight_bit = *good;
    eight_bit[34] = 8;
    EXPECT_FALSE(parse_pcm16_wav(eight_bit));
    auto odd_rate = *good;
    odd_rate[24] = 1;
    odd_rate[25] = 0;
    odd_rate[26] = 0;
    odd_rate[27] = 0;
    EXPECT_FALSE(parse_pcm16_wav(odd_rate));
    auto junk = *good;
    junk[0] = 'X';
    EXPECT_FALSE(parse_pcm16_wav(junk));
    EXPECT_FALSE(encode_pcm16_wav({24000, {}}));
}

TEST(Episode, PausesGoBetweenTurnsOnly) {
    EpisodeBuilder b(500);
    ASSERT_TRUE(b.add(tone(24000, 24000, 7)));  // 1 s
    ASSERT_TRUE(b.add(tone(24000, 12000, 9)));  // 0.5 s
    ASSERT_TRUE(b.add(tone(24000, 24000, 3)));  // 1 s
    EXPECT_DOUBLE_EQ(b.duration_seconds(), 1.0 + 0.5 + 0.5 + 0.5 + 1.0);
    auto bytes = b.finish();
    ASSERT_TRUE(bytes);
    auto pcm = parse_pcm16_wav(*bytes);
    ASSERT_TRUE(pcm);
    EXPECT_EQ(pcm->samples.front(), 7);           // no leading silence
    EXPECT_EQ(pcm->samples[24000], 0);            // the pause
    EXPECT_EQ(pcm->samples[24000 + 12000], 9);    // second turn
    EXPECT_EQ(pcm->samples.back(), 3);
}

TEST(Episode, RefusesMixedRatesEmptyTurnsAndAnythingTooLong) {
    EpisodeBuilder b;
    ASSERT_TRUE(b.add(tone(24000, 100, 1)));
    EXPECT_FALSE(b.add(tone(16000, 100, 1)));
    EXPECT_FALSE(b.add(tone(24000, 0, 1)));
    EpisodeBuilder empty;
    EXPECT_FALSE(empty.finish());
    EpisodeBuilder big;
    ASSERT_TRUE(big.add(tone(8000, 8000UL * 60 * 39, 1)));
    EXPECT_FALSE(big.add(tone(8000, 8000UL * 90, 1)));
}
