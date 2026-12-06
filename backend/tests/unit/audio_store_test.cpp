#include "storage/audio_store.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "util/sha256.hpp"

using namespace podclass;
using namespace podclass::storage;

namespace {
struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};
std::vector<std::uint8_t> bytes(std::string_view text) {
    return {text.begin(), text.end()};
}
}  // namespace

TEST(AudioStore, PutStoresUnderTheContentHash) {
    TempDir dir("podclass_audio_put");
    AudioStore store(dir.path);
    const auto data = bytes("RIFF....audio");
    const auto put = store.put(data, ".wav");
    ASSERT_TRUE(put.has_value());
    EXPECT_EQ(put->hash, util::sha256_hex(std::string_view("RIFF....audio")));
    EXPECT_TRUE(put->newly_written);
    EXPECT_EQ(put->size_bytes, data.size());
    const auto path = store.path_for(put->hash, ".wav");
    ASSERT_TRUE(path.has_value());
    EXPECT_EQ(path->parent_path().filename().string(), put->hash.substr(0, 2));
    EXPECT_EQ(std::filesystem::file_size(*path), data.size());
}

TEST(AudioStore, IdenticalContentIsStoredOnce) {
    TempDir dir("podclass_audio_dedupe");
    AudioStore store(dir.path);
    const auto a = store.put(bytes("same"), ".wav");
    const auto b = store.put(bytes("same"), ".wav");
    ASSERT_TRUE(a && b);
    EXPECT_EQ(a->hash, b->hash);
    EXPECT_TRUE(a->newly_written);
    EXPECT_FALSE(b->newly_written);
    int files = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(dir.path)) {
        files += e.is_regular_file() ? 1 : 0;
    }
    EXPECT_EQ(files, 1);  // and no leftover temp file
}

TEST(AudioStore, DifferentContentDiffers) {
    TempDir dir("podclass_audio_diff");
    AudioStore store(dir.path);
    EXPECT_NE(store.put(bytes("one"), ".wav")->hash, store.put(bytes("two"), ".wav")->hash);
}

TEST(AudioStore, RejectsEmptyAudioAndBadExtensions) {
    TempDir dir("podclass_audio_bad");
    AudioStore store(dir.path);
    EXPECT_EQ(store.put({}, ".wav").error().code, ErrorCode::InvalidArgument);
    for (const char* ext : {"wav", ".", ".WAV", "../x", ".w/v", ".verylongext"}) {
        EXPECT_EQ(store.put(bytes("x"), ext).error().code, ErrorCode::InvalidArgument) << ext;
    }
}

TEST(AudioStore, PathForRefusesTraversalAndReportsMissing) {
    TempDir dir("podclass_audio_path");
    AudioStore store(dir.path);
    EXPECT_EQ(store.path_for("../../etc/passwd", ".wav").error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(store.path_for(std::string(63, 'a'), ".wav").error().code,
              ErrorCode::InvalidArgument);
    EXPECT_EQ(store.path_for(std::string(64, 'A'), ".wav").error().code,
              ErrorCode::InvalidArgument);
    EXPECT_EQ(store.path_for(std::string(64, 'a'), ".wav").error().code, ErrorCode::NotFound);
}

TEST(AudioStore, ValidatorsAreStrict) {
    EXPECT_TRUE(AudioStore::is_valid_hash(std::string(64, '0')));
    EXPECT_FALSE(AudioStore::is_valid_hash(std::string(64, 'g')));
    EXPECT_TRUE(AudioStore::is_valid_extension(".opus"));
    EXPECT_FALSE(AudioStore::is_valid_extension(".mp3 "));
}
