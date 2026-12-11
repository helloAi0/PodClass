// ocr_engine.hpp - IOCREngine: photo of notes -> text blocks the student can review.
//
// Every block carries a confidence and a "needs review" flag, so the review screen can highlight what to check.
// docs/adr/0004-ocr-strategy.md: Gemini vision is the default engine; Tesseract (offline) stays a later adapter.
// Whatever an engine returns is a SUGGESTION: the student must confirm the text before it is taught.
#pragma once

#include <optional>
#include <stop_token>
#include <string>
#include <vector>

#include "domain/result.hpp"
#include "services/image_sanitizer.hpp"

namespace podclass::providers {

enum class OcrBlockKind { Text, Heading, Math, Code, List };

[[nodiscard]] const char* to_string(OcrBlockKind kind) noexcept;

struct OcrBox {  // fractions of the image: 0..1, origin top-left
    double x = 0, y = 0, width = 0, height = 0;
};

struct OcrBlock {
    OcrBlockKind kind = OcrBlockKind::Text;
    std::string text;               // Math blocks hold LaTeX without $ signs
    double confidence = 0;          // 0..1 as reported by the engine; NOT a calibrated probability
    bool needs_review = false;      // low confidence, math, or the engine said it was unsure
    std::optional<OcrBox> box;
};

struct OcrRequest {
    std::string image_bytes;                              // already sanitised (image_sanitizer)
    services::ImageFormat format = services::ImageFormat::Jpeg;
    int exif_orientation = 1;                             // 1..8, told to the engine because the file no longer says
    std::string language_hint;                            // "en", "hi", "hinglish" or empty
};

struct OcrResult {
    std::vector<OcrBlock> blocks;
    std::string engine;  // e.g. "gemini:gemini-3.5-flash"
};

class IOCREngine {
public:
    virtual ~IOCREngine() = default;
    [[nodiscard]] virtual Result<OcrResult> recognize(const OcrRequest& request, std::stop_token token) = 0;

protected:
    IOCREngine() = default;
    IOCREngine(const IOCREngine&) = default;
    IOCREngine& operator=(const IOCREngine&) = default;
};

}  // namespace podclass::providers
