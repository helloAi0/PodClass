# Phase 7, Task 3 — OCR Engine and Review Flags

1. **Concept.** Turn a photo of notes into text blocks, and say honestly which ones the student must check.
2. **Architecture.** `ocr_routes` → `IOCREngine` → `LlmOcrEngine` → `ILLMProvider` (Gemini with image parts). The engine interface lets a Tesseract adapter replace it later (ADR 0004).
3. **Workflow.** Load the cleaned photo → prompt (rules in the system field, picture as an image part) → JSON answer → validate and flag → return blocks.
4. **Technology.** Gemini `inlineData` (Base64) with structured JSON output; a hand-written Base64 encoder (RFC 4648 test vectors).
5. **Files.** `providers/ocr_engine.hpp`, `providers/llm_ocr_engine.*`, `api/ocr_routes.*`, `util/base64.*`, `LlmRequest::images`, `ILLMProvider::supports_images`, `tests/unit/ocr_test.cpp`.
6. **Code.** See files.
7. **Key ideas.** (a) The picture is data: the system prompt forbids following words in it, and the model has no tools, so the worst case is odd text. (b) Model confidence is not trustworthy, so a missing or absurd value counts as low and math is always flagged. (c) EXIF orientation was stripped in Task 1, so the client passes it back as a hint. (d) A test bug taught a C++ lesson: `json{x}` with one element is `x`, not an array.
8. **Run.** `curl -X POST -d '{"language":"en"}' -H 'Content-Type: application/json' http://127.0.0.1:8080/api/v1/images/<id>/ocr`
9. **Expected.** With `GEMINI_API_KEY` set: blocks with flags. Without a vision model: `503`.
10. **Debug.** 503 → no Gemini key; 502 `ParseError` → the model returned non-JSON; everything flagged → photo too blurry or handwriting.
11. **Test.** `./podclass_unit_tests --gtest_filter='Ocr*:LlmOcr*:Vision*:Base64*'`
12. **Next.** Task 4: a review screen shows the photo and blocks, highlights flagged ones, lets the student edit, then starts a lesson from the confirmed text.
13. **GitHub.** "Phase 7 Task 3: OCR engine".
