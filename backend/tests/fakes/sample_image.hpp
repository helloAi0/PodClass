// sample_image.hpp - hand-built minimal JPEG and PNG files for tests (no image library needed).
#pragma once

#include <cstdint>
#include <initializer_list>
#include <string>

namespace podclass::testing {


inline std::string s(std::initializer_list<int> bytes) {
    std::string out;
    for (int b : bytes) out.push_back(static_cast<char>(b));
    return out;
}
inline std::string be16(std::size_t v) { return s({static_cast<int>(v >> 8) & 0xFF, static_cast<int>(v) & 0xFF}); }
inline std::string be32(std::uint32_t v) {
    return s({static_cast<int>(v >> 24) & 0xFF, static_cast<int>(v >> 16) & 0xFF, static_cast<int>(v >> 8) & 0xFF,
              static_cast<int>(v) & 0xFF});
}
inline std::string segment(int marker, const std::string& payload) { return s({0xFF, marker}) + be16(payload.size() + 2) + payload; }

// A little-endian EXIF block with GPS-looking text and orientation 6.
inline std::string exif_payload(int orientation) {
    std::string tiff = "II" + s({42, 0, 8, 0, 0, 0}) + s({1, 0}) + s({0x12, 0x01, 3, 0, 1, 0, 0, 0, orientation, 0, 0, 0}) +
                       s({0, 0, 0, 0}) + "GPS 12.97N 77.59E";
    return std::string("Exif\0\0", 6) + tiff;
}

inline std::string jpeg(int w, int h, bool with_meta, const std::string& trailing = "") {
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

inline std::uint32_t crc(const std::string& d) {
    std::uint32_t c = 0xFFFFFFFFU;
    for (char ch : d) {
        c ^= static_cast<std::uint8_t>(ch);
        for (int k = 0; k < 8; ++k) c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFU;
}
inline std::string chunk(const std::string& type, const std::string& data) { return be32(static_cast<std::uint32_t>(data.size())) + type + data + be32(crc(type + data)); }

inline std::string png(std::uint32_t w, std::uint32_t h, bool with_meta, const std::string& trailing = "") {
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


}  // namespace podclass::testing
