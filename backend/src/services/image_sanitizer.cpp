#include "services/image_sanitizer.hpp"

#include <array>

namespace podclass::services {
namespace {

Error bad(std::string message) { return Error{ErrorCode::InvalidArgument, std::move(message)}; }

std::uint8_t u8(std::string_view s, std::size_t i) { return static_cast<std::uint8_t>(s[i]); }
std::uint32_t be16(std::string_view s, std::size_t i) { return (static_cast<std::uint32_t>(u8(s, i)) << 8) | u8(s, i + 1); }
std::uint32_t be32(std::string_view s, std::size_t i) { return (be16(s, i) << 16) | be16(s, i + 2); }

Result<void> check_size(std::uint32_t w, std::uint32_t h, const ImageLimits& lim) {
    if (w == 0 || h == 0) return bad("The image has no size.");
    if (w < lim.min_dimension || h < lim.min_dimension) return bad("The image is too small to hold readable notes.");
    if (w > lim.max_dimension || h > lim.max_dimension) return bad("The image is too large; please use a smaller photo.");
    if (static_cast<std::uint64_t>(w) * h > lim.max_pixels) return bad("The image has too many pixels; please use a smaller photo.");
    return {};
}

// ---- EXIF orientation (read only; bounds-checked) --------------------------------------------------------------
int read_exif_orientation(std::string_view app1) {
    // app1 = payload after the 2-byte length: "Exif\0\0" + TIFF header.
    if (app1.size() < 14 || app1.substr(0, 6) != std::string_view("Exif\0\0", 6)) return 1;
    const std::string_view t = app1.substr(6);
    const bool little = t[0] == 'I' && t[1] == 'I';
    if (!little && !(t[0] == 'M' && t[1] == 'M')) return 1;
    auto r16 = [&](std::size_t i) -> std::uint32_t {
        return little ? (u8(t, i) | (static_cast<std::uint32_t>(u8(t, i + 1)) << 8)) : be16(t, i);
    };
    auto r32 = [&](std::size_t i) -> std::uint32_t {
        return little ? (r16(i) | (r16(i + 2) << 16)) : be32(t, i);
    };
    if (t.size() < 8 || r16(2) != 42) return 1;
    const std::uint32_t ifd = r32(4);
    if (ifd > t.size() || t.size() - ifd < 2) return 1;
    const std::uint32_t count = r16(ifd);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t e = static_cast<std::size_t>(ifd) + 2 + static_cast<std::size_t>(i) * 12;
        if (e + 12 > t.size()) return 1;
        if (r16(e) == 0x0112) {
            const std::uint32_t v = r16(e + 8);
            return (v >= 1 && v <= 8) ? static_cast<int>(v) : 1;
        }
    }
    return 1;
}

// ---- JPEG --------------------------------------------------------------------------------------------------------
bool is_sof(std::uint8_t m) {
    return m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC;
}

Result<CleanImage> clean_jpeg(std::string_view in, const ImageLimits& lim) {
    CleanImage out;
    out.format = ImageFormat::Jpeg;
    out.bytes.reserve(in.size());
    out.bytes.append("\xFF\xD8", 2);
    std::size_t pos = 2;
    bool have_size = false;
    bool seen_exif = false;
    while (true) {
        if (pos + 2 > in.size()) return bad("The JPEG file is cut off.");
        if (u8(in, pos) != 0xFF) return bad("The JPEG file is damaged.");
        while (pos + 1 < in.size() && u8(in, pos + 1) == 0xFF) ++pos;  // fill bytes
        if (pos + 2 > in.size()) return bad("The JPEG file is cut off.");
        const std::uint8_t marker = u8(in, pos + 1);
        if (marker == 0xD9) {  // EOI before any scan
            return bad("The JPEG file has no picture data.");
        }
        if (marker == 0x00 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
            return bad("The JPEG file is damaged.");
        }
        if (pos + 4 > in.size()) return bad("The JPEG file is cut off.");
        const std::size_t len = be16(in, pos + 2);
        if (len < 2 || pos + 2 + len > in.size()) return bad("The JPEG file is cut off.");
        const std::string_view payload = in.substr(pos + 4, len - 2);
        const std::string_view whole = in.substr(pos, 2 + len);

        if (is_sof(marker)) {
            if (payload.size() < 6) return bad("The JPEG file is damaged.");
            out.height = be16(payload, 1);
            out.width = be16(payload, 3);
            if (auto ok = check_size(out.width, out.height, lim); !ok) return ok.error();
            have_size = true;
        }
        // Only the first EXIF block counts; a later APP1 (XMP, say) must not reset the value to "upright".
        if (marker == 0xE1 && !seen_exif && payload.substr(0, 6) == std::string_view("Exif\0\0", 6)) {
            seen_exif = true;
            out.exif_orientation = read_exif_orientation(payload);
        }

        // Keep only what draws the picture. APP0 (JFIF) and APP14 (Adobe colour transform) are kept; all other
        // application segments (EXIF, XMP, ICC, thumbnails) and comments are dropped.
        const bool drop = (marker >= 0xE1 && marker <= 0xEF && marker != 0xEE) || marker == 0xFE;
        if (!drop) out.bytes.append(whole);
        pos += 2 + len;

        if (marker == 0xDA) {  // start of scan: entropy-coded data follows until a real marker
            if (!have_size) return bad("The JPEG file is damaged.");
            std::size_t p = pos;
            while (true) {
                if (p + 1 >= in.size()) return bad("The JPEG file is cut off.");
                if (u8(in, p) == 0xFF) {
                    const std::uint8_t n = u8(in, p + 1);
                    if (n == 0x00 || (n >= 0xD0 && n <= 0xD7) || n == 0xFF) {
                        p += (n == 0xFF) ? 1 : 2;
                        continue;
                    }
                    break;  // a real marker
                }
                ++p;
            }
            out.bytes.append(in.substr(pos, p - pos));
            pos = p;
            if (u8(in, pos + 1) == 0xD9) {  // EOI: the image ends here; anything after it is discarded
                out.bytes.append("\xFF\xD9", 2);
                out.removed_bytes = in.size() - out.bytes.size();
                return out;
            }
            // another marker (next scan of a progressive file, tables): loop continues
        }
    }
}

// ---- PNG ---------------------------------------------------------------------------------------------------------
std::uint32_t crc32_png(std::string_view data) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
            t[n] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFU;
    for (char ch : data) c = table[(c ^ static_cast<std::uint8_t>(ch)) & 0xFFU] ^ (c >> 8);
    return c ^ 0xFFFFFFFFU;
}

Result<CleanImage> clean_png(std::string_view in, const ImageLimits& lim) {
    CleanImage out;
    out.format = ImageFormat::Png;
    out.bytes.append(in.substr(0, 8));
    std::size_t pos = 8;
    bool first = true;
    bool have_idat = false;
    while (true) {
        if (pos + 12 > in.size()) return bad("The PNG file is cut off.");
        const std::uint32_t len = be32(in, pos);
        if (len > in.size() || pos + 12 + static_cast<std::size_t>(len) > in.size()) return bad("The PNG file is cut off.");
        const std::string_view type = in.substr(pos + 4, 4);
        const std::string_view type_and_data = in.substr(pos + 4, 4 + static_cast<std::size_t>(len));
        if (crc32_png(type_and_data) != be32(in, pos + 8 + len)) return bad("The PNG file is damaged.");

        if (first) {
            if (type != "IHDR" || len != 13) return bad("The PNG file is damaged.");
            out.width = be32(in, pos + 8);
            out.height = be32(in, pos + 12);
            if (auto ok = check_size(out.width, out.height, lim); !ok) return ok.error();
            first = false;
        }
        const bool keep = type == "IHDR" || type == "PLTE" || type == "IDAT" || type == "IEND" || type == "tRNS";
        if (keep) out.bytes.append(in.substr(pos, 12 + static_cast<std::size_t>(len)));
        if (type == "IDAT") have_idat = true;
        pos += 12 + static_cast<std::size_t>(len);
        if (type == "IEND") {
            if (!have_idat) return bad("The PNG file has no picture data.");
            out.removed_bytes = in.size() - out.bytes.size();  // metadata chunks and anything after IEND
            return out;
        }
    }
}

}  // namespace

std::string_view mime_type(ImageFormat format) noexcept {
    return format == ImageFormat::Jpeg ? "image/jpeg" : "image/png";
}

Result<CleanImage> sanitize_image(std::string_view bytes, const ImageLimits& limits) {
    if (bytes.empty()) return bad("The upload is empty.");
    if (bytes.size() > limits.max_bytes) return bad("The image file is too large.");
    if (bytes.size() >= 3 && u8(bytes, 0) == 0xFF && u8(bytes, 1) == 0xD8 && u8(bytes, 2) == 0xFF) {
        return clean_jpeg(bytes, limits);
    }
    if (bytes.size() >= 8 && bytes.substr(0, 8) == std::string_view("\x89PNG\r\n\x1A\n", 8)) {
        return clean_png(bytes, limits);
    }
    return bad("This is not a JPEG or PNG image.");
}

}  // namespace podclass::services
