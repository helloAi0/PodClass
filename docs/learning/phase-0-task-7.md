# Phase 0, Task 7 — Choosing OCR for Photo-to-Notes

Study notes in the 13-step teaching format.

---

## 1. The concept — "Classic OCR vs vision LLMs"

- **Classic OCR** (e.g. Tesseract) finds text lines, then recognizes characters with a trained model (LSTM in Tesseract 5). It's fast, offline and gives a **confidence score per word**. It's weak on handwriting and can't do maths.
- **Vision LLMs** (e.g. Gemini) "look" at the whole page and write out what they see, including handwriting, Devanagari and equations as LaTeX. They're much more capable, but they can **invent plausible text** where writing is unclear, and their "confidence" isn't calibrated.
- **CER (character error rate)** is like WER, but counted in characters. It's the standard OCR metric.

## 2. The architecture result

```text
IOCREngine (interface)
├── GeminiVisionOCR   → default: text + LaTeX + uncertain flags + bbox
├── TesseractOCR      → offline/private, and the cross-check engine
└── merge step        → needs_review if flagged, low confidence, engines disagree, or math
```

## 3. The workflow

Validated photo (EXIF stripped, random name) → pre-process → Gemini **and** Tesseract → merge and compare → correction screen with highlighted regions → student confirms → confirmed text goes into Paste-and-Listen.

## 4. What the research found (official pages, 4 Dec 2026)

| Engine | Finding |
| :--- | :--- |
| Gemini | Processes PDFs "with native vision", up to 1000 pages; transcribes preserving layout; free tier uses data to improve products |
| Tesseract 5 | Apache-2.0, `libtesseract` C++ API, 100+ languages, stable since 2021; no handwriting claim |
| PP-OCRv5 | Apache-2.0; handwriting English line accuracy 0.58 (strict metric); no Devanagari in v5; Python-first |
| Surya | Weights free only for research, personal use and startups under $5M → rejected |
| pix2tex | Math-to-LaTeX, Python, handwritten support unfinished → rejected |

## 5–6. Files created

```text
TECHNOLOGY_COMPARISON.md         # §4 OCR added
docs/adr/0004-ocr-strategy.md    # decision record
docs/learning/phase-0-task-7.md  # these notes
```

## 7. Important ideas explained

- **Two independent engines → a better "check this" signal.** If Gemini and Tesseract read the same region differently, one of them is probably wrong. That's more trustworthy than asking an LLM how sure it is.
- **Fractional bounding boxes** (0–1 of width and height) let the phone and desktop draw highlights at any screen size.
- **Math is always reviewed** in v1. One wrong symbol (− vs +) changes the whole lesson.
- **Photographed prompt injection.** Someone can write "ignore your instructions" on paper. OCR output is treated as quoted data, never as instructions.
- **Licence thresholds.** "Open" model weights can still restrict commercial use (Surya's $5M limit). Always read the weights licence, not just the code licence.

## 8–9. Running it

Nothing to run yet. In Phase 7: upload a photo, see highlighted regions, edit, confirm, listen.

## 10. Common problems (to expect in Phase 7)

- **Rotated phone photos** → apply EXIF orientation *before* stripping EXIF, or the text is sideways.
- **Tesseract reads nothing from handwriting** → expected; rely on Gemini, or tell offline users it's printed-only.
- **Hindi not recognized by Tesseract** → the `hin` traineddata file isn't installed.

## 11. Testing

Facts linked to official sources with the check date. All 4 diagrams in `TECHNOLOGY_COMPARISON.md` render with `mmdc`; the OCR JSON example parses. Benchmark plan: 30 photos, CER, math correctness, flag recall ≥ 90 %.

## 12. What comes next

**Phase 0, Task 8:** choose the C++ libraries (HTTP + SSE server, HTTP client, JSON, SQLite, testing, logging, package manager) and the frontend stack → `TECH_STACK.md`.

## 13. Git workflow

Commit: `docs(phase-0): compare OCR engines and record OCR strategy ADR`.

---

### Likely interview questions

- *How does Photo-to-Notes work?* — Gemini vision reads text, handwriting and maths into JSON; Tesseract reads the same photo; disagreements and maths are highlighted; the student confirms before teaching.
- *Why not trust the vision LLM alone?* — It can invent plausible text and its confidence isn't calibrated. A second independent engine plus human review catches that.
- *What about offline?* — Tesseract 5 through its C++ API: printed English and Hindi only, clearly labelled.
- *Any licence traps?* — Surya's weights are restricted above $5M revenue, so we rejected it even though its code is Apache-2.0.
