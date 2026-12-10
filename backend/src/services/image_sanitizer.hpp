// image_sanitizer.hpp - decide whether uploaded bytes are really a photo, and strip what must not be kept.
//
// SECURITY_AND_PRIVACY.md section 5 (TB2): an upload is untrusted. This module looks at the BYTES, never at the
// file name or the Content-Type the client claims:
//   1. magic bytes decide the format (only JPEG and PNG; a renamed .exe never matches);
//   2. the file must be structurally sound (every segment/chunk fits inside the file, PNG chunk checksums match);
//   3. size, width, height and pixel count stay under limits (a tiny file can claim a huge image: "pixel bomb");
//   4. everything that is not needed to draw the picture is REMOVED: EXIF (GPS, camera, time), XMP, comments,
//      text chunks, colour profiles, and any bytes after the end of the image (a common place to hide a payload).
//
// This is "strip", not "decode and re-encode" as section 5 of the security document ultimately wants: no image
// decoder is linked yet. Stripping removes all metadata for certain; hidden data INSIDE the pixel stream is not
// touched. Re-encoding stays a follow-up (see the Phase 7 review). The EXIF orientation is read BEFORE it is
// removed and returned, because a phone photo without it can look sideways; the caller must tell the OCR engine.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "domain/result.hpp"

namespace podclass::services {

enum class ImageFormat { Jpeg, Png };

[[nodiscard]] std::string_view mime_type(ImageFormat format) noexcept;

struct ImageLimits {
    std::size_t max_bytes = 8U * 1024U * 1024U;      // 8 MiB: a 12-megapixel phone photo is 2-5 MB
    std::uint32_t max_dimension = 10000;             // longest side, pixels
    std::uint64_t max_pixels = 40ULL * 1000 * 1000;  // 40 megapixels; larger images cost too much memory to decode
    std::uint32_t min_dimension = 16;                // smaller is not a page of notes
};

struct CleanImage {
    ImageFormat format = ImageFormat::Jpeg;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    int exif_orientation = 1;        // 1..8 as in the EXIF standard; 1 = upright / unknown
    std::string bytes;               // the cleaned file, safe to store
    std::size_t removed_bytes = 0;   // input size minus output size (metadata + trailing data)
};

// InvalidArgument (HTTP 400) with a message that is safe to show the user, for anything wrong with the file.
[[nodiscard]] Result<CleanImage> sanitize_image(std::string_view bytes, const ImageLimits& limits = {});

}  // namespace podclass::services
