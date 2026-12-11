# Phase 7 Review and Sign-off

- **Phase:** 7 — Photo-to-Notes (OCR) & Voice Input (STT) (Modules E and F)
- **Review date:** 11 December 2026
- **Result:** ⚠️ **Built and tested; one acceptance item is open** (a real reader on a printed-page sample needs your Gemini key). Phase 8 may start.

## 1. What Phase 7 produced
| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | Image sanitiser: type from magic bytes, structure checks, limits, EXIF/GPS/XMP/trailing data removed | [task-1](learning/phase-7-task-1.md) |
| 2 | `POST/GET/DELETE /api/v1/images`, random-name store with caps, per-route body limit | [task-2](learning/phase-7-task-2.md) |
| 3 | `IOCREngine`, Gemini vision, review flags (low confidence, uncertain, every equation), `POST /images/{id}/ocr` | [task-3](learning/phase-7-task-3.md) |
| 4 | Photo review screen: check or edit highlighted parts before use; photo deleted afterwards | [task-4](learning/phase-7-task-4.md) |
| 5 | `/api/v1/stt`, offline Whisper engine, browser recorder (16 kHz WAV), editable transcript | [task-5](learning/phase-7-task-5.md) |
| 6 | Fixed audio set, WER tool, first measurement ([results](stt-sample/RESULTS.md)) | [task-6](learning/phase-7-task-6.md) |

## 2. Test evidence
Backend 412 unit + 26 integration under ASan/UBSan; frontend 194 unit; 12 Playwright tests (mock backend, Chromium, fake microphone) with axe scans; bundle check clean. Real-server runs: photo with GPS/EXIF and trailing bytes stored clean; renamed program rejected; real Whisper `tiny.en` transcribed two human recordings correctly (0.7 s and 1.3 s).

## 3. Acceptance criteria
| Criterion | Result | Evidence and limit |
| :--- | :--- | :--- |
| Printed-page sample set: text extracted and reviewable; low-confidence regions highlighted | ⚠️ **half — open** | The flagging rules, review screen and endpoint are built and tested with scripted readers. **No real OCR ran: no live Gemini call was made and no printed-page sample set exists yet.** Needs your key. |
| Renamed non-image file (e.g. `.exe` → `.jpg`) is rejected | ✅ | Unit, route and e2e tests; real server returned 400 for a fake `.jpg` program and for junk. |
| Uploaded images have no GPS/EXIF data in storage | ✅ (with limit) | Verified on hand-built JPEG/PNG files through the real server: the stored (and re-downloaded) file has no EXIF, XMP, comment or trailing bytes. **No real phone photo was tried**, and the cleaning strips metadata rather than re-encoding the picture. |
| Spoken English question → transcript shown → editable → answered aloud | ✅ (with limit) | Real Whisper on real speech; browser recording and editing in a Playwright journey; answering aloud uses the Phase 5 tutor (scripted LLM in tests). No single run used a real microphone, real LLM and real voice together. |
| Measured word error rate recorded on a small fixed audio set | ✅ (English only) | 6.5 % over 38 files / 336 words; clean 4.4 %, noisy 12.2 %, human clips 4.5 %. **Tiny, mostly synthetic, English only.** Names and technical terms were dropped ("Ohm's law" → "law"). |

## 4. Open items carried forward
1. **Real OCR run** with your Gemini key on a printed page (and later handwriting and Hindi); flags' usefulness unmeasured. Gate for the open criterion.
2. **Hindi/Hinglish speech-to-text:** no model run, no measurement. ADR 0003's contingency (IndicConformer) stays on the table.
3. ADR 0003's default **Groq cloud Whisper** and ADR 0004's **Tesseract** offline OCR are not built; the engine interfaces allow both.
4. **Speak-to-interrupt / voice activity detection** is not built (the student presses a button).
5. **Photos left on the server** after an abrupt browser close stay until deleted or the store cap (200 files / 256 MiB) is hit: no age-based cleanup yet.
6. **Re-encoding** images (the full security-document requirement) and **HEIC/WebP** support.
7. Review panel and recording indicator not checked in dark mode or at 360 px; Chromium only; Windows run of the STT build untested.
8. **No authentication until Phase 10:** anyone who can reach the server can read an uploaded photo if they know its id (random 64-bit id); keep it on loopback.
9. From earlier phases: Phase 6's live-LLM and native-speaker items, CI results since 12e3859 (the repository moved to `tahaudaipurwala/PodClass`), tags v0.2.0–v0.4.0, Gate G2.
