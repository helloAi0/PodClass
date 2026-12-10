#include <gtest/gtest.h>

#include <array>
#include <string>

#include "services/image_sanitizer.hpp"

using namespace podclass;
using namespace podclass::services;

namespace {

std::string s(std::initializer_list<int> bytes) {
    std::string out;
    for (int b : bytes) out.push_back(static_cast<char>(b));
    return out;
}
std::string be16(std::size_t v) { return s({static_cast<int>(v >> 8) & 0xFF, static_cast<int>(v) & 0xFF}); }
std::string be32(std::uint32_t v) {
    return s({static_cast<int>(v >> 24) & 0xFF, static_cast<int>(v >> 16) & 0xFF, static_cast<int>(v >> 8) & 0xFF,
              static_cast<int>(v) & 0xFF});
}
std::string segment(int marker, const std::string& payload) { return s({0xFF, marker}) + be16(payload.size() + 2) + payload; }

// A little-endian EXIF block with GPS-looking text and orientation 6.
std::string exif_payload(int orientation) {
    std::string tiff = "II" + s({42, 0, 8, 0, 0, 0}) + s({1, 0}) + s({0x12, 0x01, 3, 0, 1, 0, 0, 0, orientation, 0, 0, 0}) +
                       s({0, 0, 0, 0}) + "GPS 12.97N 77.59E";
    return std::string("Exif\0\0", 6) + tiff;
}

std::string jpeg(int w, int h, bool with_meta, const std::string& trailing = "") {
    std::string f = s({0xFF, 0xD8});
    f += segment(0xE0, std::string("JFIF\0\x01\x01\0\0\x01\0\x01\0\0", 14));
    if (with_meta) {
        f += segment(0xE1, exif_payload(6));
        f += segment(0xE1, "http://ns.adobe.com/xap/1.0/\0<x:xmpmeta/>");
        f += segment(0xFE, "shot at home");
    }
    f += segment(0xC0, s({8, h >> 8, h & 0xFF, w >> 8, w & 0xFF, 1, 1, 0x11, 0}));
    f += segment(0xDA, s({1, 1, 0, 0, 63, 0}));
    f += s({0x12, 0x34, 0xFF, 0x00, 0x56, 0xFF, 0xD0, 0x78});  // entropy data with a stuffed byte and a restart marker
    f += s({0xFF, 0xD9}) + trailing;
    return f;
}

std::uint32_t crc(const std::string& d) {
    std::uint32_t c = 0xFFFFFFFFU;
    for (char ch : d) {
        c ^= static_cast<std::uint8_t>(ch);
        for (int k = 0; k < 8; ++k) c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFU;
}
std::string chunk(const std::string& type, const std::string& data) { return be32(static_cast<std::uint32_t>(data.size())) + type + data + be32(crc(type + data)); }

std::string png(std::uint32_t w, std::uint32_t h, bool with_meta, const std::string& trailing = "") {
    std::string f = s({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A});
    f += chunk("IHDR", be32(w) + be32(h) + s({8, 2, 0, 0, 0}));
    if (with_meta) {
        f += chunk("eXIf", exif_payload(3));
        f += chunk("tEXt", std::string("Comment\0GPS 12.97N", 18));
    }
    f += chunk("IDAT", "pixels");
    f += chunk("IEND", "");
    return f + trailing;
}

}  // namespace

TEST(ImageSanitizer, AcceptsAJpegAndRemovesExifXmpAndComments) {
    const std::string in = jpeg(640, 480, true);
    auto r = sanitize_image(in);
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->format, ImageFormat::Jpeg);
    EXPECT_EQ(r->width, 640U);
    EXPECT_EQ(r->height, 480U);
    EXPECT_EQ(r->exif_orientation, 6);  // read before it was removed
    EXPECT_EQ(r->bytes.find("GPS"), std::string::npos);
    EXPECT_EQ(r->bytes.find("Exif"), std::string::npos);
    EXPECT_EQ(r->bytes.find("xmpmeta"), std::string::npos);
    EXPECT_EQ(r->bytes.find("shot at home"), std::string::npos);
    EXPECT_NE(r->bytes.find("JFIF"), std::string::npos);  // the picture header stays
    EXPECT_EQ(r->removed_bytes, in.size() - r->bytes.size());
    EXPECT_EQ(sanitize_image(r->bytes)->bytes, r->bytes);  // cleaning is idempotent
}

TEST(ImageSanitizer, KeepsEntropyDataWithStuffedBytesAndRestartMarkers) {
    auto r = sanitize_image(jpeg(100, 100, false));
    ASSERT_TRUE(r);
    EXPECT_EQ(r->bytes, jpeg(100, 100, false));
}

TEST(ImageSanitizer, DropsBytesHiddenAfterTheJpegEnds) {
    auto r = sanitize_image(jpeg(100, 100, false, "MZ-hidden-program"));
    ASSERT_TRUE(r);
    EXPECT_EQ(r->bytes.find("hidden"), std::string::npos);
    EXPECT_EQ(r->bytes.substr(r->bytes.size() - 2), s({0xFF, 0xD9}));
}

TEST(ImageSanitizer, AcceptsAPngAndRemovesMetadataChunksAndTrailingData) {
    const std::string in = png(320, 200, true, "EXTRA-PAYLOAD");
    auto r = sanitize_image(in);
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->format, ImageFormat::Png);
    EXPECT_EQ(r->width, 320U);
    EXPECT_EQ(r->height, 200U);
    EXPECT_EQ(r->bytes.find("GPS"), std::string::npos);
    EXPECT_EQ(r->bytes.find("eXIf"), std::string::npos);
    EXPECT_EQ(r->bytes.find("EXTRA"), std::string::npos);
    EXPECT_EQ(r->bytes, png(320, 200, false));
}

TEST(ImageSanitizer, RejectsAnExecutableRenamedToAnImage) {
    EXPECT_FALSE(sanitize_image(std::string("MZ\x90\0\x03\0\0\0 This program cannot be run in DOS mode", 45)));
    EXPECT_FALSE(sanitize_image("\x7f" "ELF\x02\x01\x01"));
    EXPECT_FALSE(sanitize_image("<svg onload=alert(1)></svg>"));
    EXPECT_FALSE(sanitize_image("GIF89a......"));
    EXPECT_FALSE(sanitize_image(""));
    auto r = sanitize_image("not an image at all");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
}

TEST(ImageSanitizer, RejectsOversizeFilesAndPixelBombs) {
    ImageLimits small;
    small.max_bytes = 100;
    EXPECT_FALSE(sanitize_image(jpeg(100, 100, true), small));
    EXPECT_FALSE(sanitize_image(jpeg(20000, 100, false)));   // too long a side
    EXPECT_FALSE(sanitize_image(jpeg(9000, 9000, false)));   // 81 megapixels from a 100-byte file
    EXPECT_FALSE(sanitize_image(png(65535, 65535, false)));
    EXPECT_FALSE(sanitize_image(jpeg(8, 8, false)));          // too small to be notes
    EXPECT_FALSE(sanitize_image(jpeg(0, 100, false)));
    EXPECT_TRUE(sanitize_image(jpeg(4000, 3000, false)));     // a normal phone photo
}

TEST(ImageSanitizer, RejectsDamagedAndTruncatedFiles) {
    const std::string good = jpeg(100, 100, true);
    for (std::size_t cut = 3; cut < good.size(); cut += 3) {
        // every truncation must fail cleanly (no crash, no read past the end - run under ASan)
        EXPECT_FALSE(sanitize_image(good.substr(0, cut))) << "cut at " << cut;
    }
    const std::string p = png(100, 100, false);
    for (std::size_t cut = 8; cut < p.size(); cut += 2) EXPECT_FALSE(sanitize_image(p.substr(0, cut))) << "cut at " << cut;
    std::string flipped = p;
    flipped[flipped.size() - 20] ^= 0x01;  // inside IDAT: checksum no longer matches
    EXPECT_FALSE(sanitize_image(flipped));
}

TEST(ImageSanitizer, SurvivesLengthFieldsThatPointOutsideTheFile) {
    std::string f = s({0xFF, 0xD8}) + s({0xFF, 0xE1, 0xFF, 0xFF}) + "short";
    EXPECT_FALSE(sanitize_image(f));
    std::string p = s({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A}) + be32(0xFFFFFFFFU) + "IHDR";
    EXPECT_FALSE(sanitize_image(p));
}

TEST(ImageSanitizer, BadExifOrientationIsTreatedAsUpright) {
    std::string bad_exif = s({0xFF, 0xD8}) + segment(0xE1, exif_payload(9)) + segment(0xC0, s({8, 0, 64, 0, 64, 1, 1, 0x11, 0})) +
                           segment(0xDA, s({1, 1, 0, 0, 63, 0})) + s({1, 2, 0xFF, 0xD9});
    auto r = sanitize_image(bad_exif);
    ASSERT_TRUE(r);
    EXPECT_EQ(r->exif_orientation, 1);
    std::string truncated_exif = s({0xFF, 0xD8}) + segment(0xE1, std::string("Exif\0\0II", 8)) +
                                 segment(0xC0, s({8, 0, 64, 0, 64, 1, 1, 0x11, 0})) + segment(0xDA, s({1, 1, 0, 0, 63, 0})) +
                                 s({1, 2, 0xFF, 0xD9});
    EXPECT_EQ(sanitize_image(truncated_exif)->exif_orientation, 1);
}

TEST(ImageSanitizer, ReportsTheMimeType) {
    EXPECT_EQ(mime_type(ImageFormat::Jpeg), "image/jpeg");
    EXPECT_EQ(mime_type(ImageFormat::Png), "image/png");
}
