# ADR 0004 — OCR, Handwriting and Math Recognition Strategy

- **Status:** Accepted
- **Date:** 2026-12-04
- **Phase:** 0, Task 7
- **Details:** [TECHNOLOGY_COMPARISON.md §4](../../TECHNOLOGY_COMPARISON.md#4-ocr--handwriting--math-recognition)

## Context

Module E must turn phone photos of printed and handwritten notes, in English and Hindi and with equations, into text the student can confirm. On 4 Dec 2026:

- Tesseract 5 (Apache-2.0, C++ API, 100+ languages) is strong on printed text but makes no handwriting claim.
- PP-OCRv5 handles handwriting but its main model has no Devanagari and is Python-first.
- Surya's weights are free only for research, personal use and startups under $5M.
- pix2tex is research-grade for math.
- Gemini processes documents "with native vision" and can transcribe preserving layout, but its confidence is not calibrated and its free tier uses content to improve products.

## Decision

1. All OCR goes behind `IOCREngine`.
2. **Default:** Gemini vision through the existing `GeminiProvider`, prompted for JSON blocks (text, LaTeX for math, an uncertainty flag, a fractional bbox).
3. **Offline / Private mode:** Tesseract 5 (`eng` + `hin`) via `libtesseract`.
4. **Cross-check:** run Tesseract on the same photo and flag regions where the engines disagree or Tesseract confidence is low.
5. **Math regions are always flagged** for review in v1.
6. **Student review is mandatory** before any OCR text is taught.

## Consequences

- **Positive:** Best free quality for handwriting, Hindi and math, with no new API key. An honest, engine-independent uncertainty signal. Offline path in native C++.
- **Negative:** Two engines per photo cost extra CPU time. Offline mode can't read handwriting or math. Cloud mode sends photos to Google, so we need a notice and Private mode.
- **Follow-up:** Phase 7 benchmark: CER per category, math correctness, flag recall.
