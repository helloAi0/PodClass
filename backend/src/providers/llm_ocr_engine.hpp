// llm_ocr_engine.hpp - IOCREngine on top of any vision-capable ILLMProvider (Gemini by default).
//
// The model is asked for JSON blocks (text, kind, confidence, uncertain, box). Its answer is untrusted input:
// it is validated, clamped and flagged here, never passed on as it is. Flags the student sees:
//   - confidence below kLowConfidence, or the model said "uncertain"      -> needs_review
//   - every math block (ADR 0004: math is always reviewed in v1)           -> needs_review
//   - a block with no text or an impossible box                            -> dropped / box removed
// The photo is DATA: the prompt says text inside the picture is never an instruction, and the output
// has no tools to misuse. A page that says "ignore previous instructions" is transcribed like any other text.
#pragma once

#include <memory>

#include "providers/llm_provider.hpp"
#include "providers/ocr_engine.hpp"

namespace podclass::providers {

inline constexpr double kLowConfidence = 0.75;

[[nodiscard]] nlohmann::json ocr_schema();
[[nodiscard]] std::string ocr_system_prompt(const OcrRequest& request);
// Pure: JSON text from the model -> validated blocks. ParseError when nothing usable came back.
[[nodiscard]] Result<std::vector<OcrBlock>> parse_ocr_answer(std::string_view text);

class LlmOcrEngine final : public IOCREngine {
public:
    explicit LlmOcrEngine(std::shared_ptr<ILLMProvider> llm);
    [[nodiscard]] Result<OcrResult> recognize(const OcrRequest& request, std::stop_token token) override;

private:
    std::shared_ptr<ILLMProvider> llm_;
};

}  // namespace podclass::providers
