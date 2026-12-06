#include "audio/wav_writer.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>

using namespace podclass;
using namespace podclass::audio;

namespace {

std::uint32_t u32(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) |
           (static_cast<std::uint32_t>(b[at + 2]) << 16) |
           (static_cast<std::uint32_t>(b[at + 3]) << 24);
}
std::int16_t s16(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::int16_t>(
        static_cast<std::uint16_t>(b[at] | (static_cast<unsigned>(b[at + 1]) << 8)));
}

}  // namespace

TEST(WavWriter, HeaderIsCorrectCanonical44Bytes) {
    AudioClip clip{{0.0F, 0.5F, -0.5F, 1.0F}, 24000};
    auto bytes = encode_wav_pcm16(clip);
    ASSERT_TRUE(bytes.has_value());
    ASSERT_EQ(bytes->size(), 44U + 8U);
    EXPECT_EQ(std::string(bytes->begin(), bytes->begin() + 4), "RIFF");
    EXPECT_EQ(u32(*bytes, 4), 36U + 8U);
    EXPECT_EQ(std::string(bytes->begin() + 8, bytes->begin() + 12), "WAVE");
    EXPECT_EQ(std::string(bytes->begin() + 12, bytes->begin() + 16), "fmt ");
    EXPECT_EQ(u32(*bytes, 16), 16U);
    EXPECT_EQ(s16(*bytes, 20), 1);  // PCM
    EXPECT_EQ(s16(*bytes, 22), 1);  // mono
    EXPECT_EQ(u32(*bytes, 24), 24000U);
    EXPECT_EQ(u32(*bytes, 28), 48000U);  // byte rate
    EXPECT_EQ(s16(*bytes, 32), 2);       // block align
    EXPECT_EQ(s16(*bytes, 34), 16);      // bits
    EXPECT_EQ(std::string(bytes->begin() + 36, bytes->begin() + 40), "data");
    EXPECT_EQ(u32(*bytes, 40), 8U);
}

TEST(WavWriter, SamplesAreScaledClampedAndNanIsSilence) {
    AudioClip clip{{0.5F, -1.0F, 2.0F, -3.0F, std::numeric_limits<float>::quiet_NaN()}, 8000};
    auto bytes = encode_wav_pcm16(clip);
    ASSERT_TRUE(bytes.has_value());
    EXPECT_EQ(s16(*bytes, 44), 16384);  // 0.5 * 32767 rounded
    EXPECT_EQ(s16(*bytes, 46), -32767);
    EXPECT_EQ(s16(*bytes, 48), 32767);   // clamped
    EXPECT_EQ(s16(*bytes, 50), -32767);  // clamped
    EXPECT_EQ(s16(*bytes, 52), 0);       // NaN
}

TEST(WavWriter, RejectsEmptyClipAndBadSampleRate) {
    EXPECT_EQ(encode_wav_pcm16(AudioClip{{}, 24000}).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(encode_wav_pcm16(AudioClip{{0.1F}, 0}).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(encode_wav_pcm16(AudioClip{{0.1F}, -1}).error().code, ErrorCode::InvalidArgument);
}

TEST(WavWriter, DurationIsSamplesOverRate) {
    AudioClip clip{std::vector<float>(12000, 0.0F), 24000};
    EXPECT_DOUBLE_EQ(clip.duration_seconds(), 0.5);
    EXPECT_DOUBLE_EQ(AudioClip{}.duration_seconds(), 0.0);
}

TEST(WavWriter, WritesFileCreatingFoldersAndLeavesNoPartFile) {
    const auto dir = std::filesystem::temp_directory_path() / "podclass_wav_test" / "a" / "b";
    std::filesystem::remove_all(dir.parent_path().parent_path());
    const auto file = dir / "x.wav";
    ASSERT_TRUE(write_wav_file(file, AudioClip{{0.1F, 0.2F}, 16000}).has_value());
    EXPECT_EQ(std::filesystem::file_size(file), 48U);
    EXPECT_FALSE(std::filesystem::exists(dir / "x.wav.part"));
    std::filesystem::remove_all(dir.parent_path().parent_path());
}

TEST(WavWriter, WriteFailsCleanlyWhenFolderIsAFile) {
    const auto base = std::filesystem::temp_directory_path() / "podclass_wav_block";
    std::filesystem::remove_all(base);
    { std::ofstream(base) << "x"; }
    auto r = write_wav_file(base / "sub" / "x.wav", AudioClip{{0.1F}, 16000});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::Internal);
    std::filesystem::remove_all(base);
}
