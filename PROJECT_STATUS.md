# PROJECT_STATUS.md

Live milestone tracker for **PodClass**. Updated at the end of every task.

---

## Current Position

| Field | Value |
| :--- | :--- |
| **Current phase** | Phase 8 — Podcast Generation Studio *(built; two criteria partly proven)* |
| **Last completed task** | Phase 8, Task 7 — Phase 8 review ([review](docs/PHASE_8_REVIEW.md)); Task 6 ([notes](docs/learning/phase-8-task-6.md), [results](docs/podcast-sample/RESULTS.md)) |
| **Next task** | Phase 9, Task 1 — see PROJECT_PLAN.md |
| **Open gates** | G1–G8 in [docs/PHASE_0_REVIEW.md](docs/PHASE_0_REVIEW.md#6-open-gates-carried-forward) |

---

## Phase 3 Task Plan

| # | Task | Status |
| :--- | :--- | :--- |
| 1 | `podclass_server`: router, gateway (limits, rate limit, error envelope), health endpoint | ✅ |
| 2 | SQLite repository + migrations; content-hashed audio store | ✅ |
| 3 | Job scheduler (worker pool, cancellation) + `POST /api/v1/lessons` (202) running the Phase 2 pipeline | ✅ |
| 4 | SSE event hub: `GET /lessons/{id}/events` (`segment.ready`, progressive); `POST .../cancel` (`GET /lessons/{id}` and the list were done in Task 3) | ✅ |
| 5 | Audio endpoint with `Range` (206) | ✅ |
| 6 | `API_SPECIFICATION.md`; restart-persistence test; Phase 3 review | ✅ |

## Phase 2 Task Plan

| # | Task | Status |
| :--- | :--- | :--- |
| 1 | `ILLMProvider`, `IHttpClient`, Gemini adapter (fake-HTTP tests) | ✅ |
| 2 | HTTPS client (cpp-httplib + OpenSSL), config/`.env`, `podclass-cli ask`: first live call | ✅ (live call pending your key) |
| 3 | Lesson JSON schema + Explanation Engine (prompt, validation, one repair attempt, no LaTeX in `spoken_text`) | ✅ |
| 4 | OpenAI-compatible adapter (Groq) + fallback chain; Gate G4 | ✅ (docs-confirmed; live check pending) |
| 5 | `ITTSEngine` + sherpa-onnx spike → WAV per segment; Gates G2/G3 | ✅ (G3 on Linux verified; your Windows run pending) |
| 6 | `podclass-cli` end to end; LLM benchmark (G5); Phase 2 review | ✅ (benchmark harness done; live numbers pending your keys) |

## Phase 6 Plan (languages and voices)

| Task | Deliverable | Status |
| :--- | :--- | :--- |
| 1 | Voice library (6 original personas), licence rows, `GET /voices`, ADR 0007 (Hindi speech path) | ✅ |
| 2 | Speech engine: Kokoro multi-language + espeak-ng phonemiser (separate process); each language spoken by its default persona | ✅ |
| 3 | Voice choice per lesson (request field, stored, tutor answers use it) + preview endpoint | ✅ |

| 4 | Language in prompts: Hindi and Hinglish rules, script/language checks | ✅ |
| 5 | Web settings: language and voice, preview | next |
| 6 | 5-lesson Hindi sample + native-speaker rating protocol (the rating itself is yours) | |
| 7 | Phase 6 review and sign-off | |

### Phase 7, Task 6 — Word Error Rate and Review

- **Done:** fixed question set + tools (`docs/stt-sample/`); first measurement with Whisper `tiny.en`: **6.5 % WER overall** (38 files, 336 words): synthetic clean 4.4 %, noisy 12.2 %, two human clips 4.5 %; 7–11× faster than real time on 2 CPU threads. `docs/PHASE_7_REVIEW.md` written; 4 of 5 acceptance items ticked, the real-OCR item left open.
- **Finding:** names and technical terms get dropped ("Ohm's law" → "law"); the editable transcript is the safeguard.
- **Limits:** tiny, mostly synthetic, English only; no Hindi; numerals/spelling variants counted as errors.

### Phase 7, Task 5 — Spoken Questions (Speech-to-Text)

- **Done:** `ISTTEngine`; `SherpaSttEngine` (offline Whisper via sherpa-onnx, model folder `PODCLASS_STT_MODEL_DIR`, English-only models detected by `.en`); strict WAV reader (16 kHz, mono, 16-bit, ≤ 60 s, chunk sizes checked); `GET/POST /api/v1/stt` (503 without a model, language hints checked, audio never stored); browser recorder (microphone → 16 kHz WAV in the browser, no audio decoder needed on the server, visible "Recording" indicator, microphone released on stop/cancel/leave, ≤ 30 s, too-short and silent recordings caught); **Speak your question** button in the tutor panel, hidden when the server has no speech-to-text; the transcript only fills the question box — the student checks/edits it and presses Ask.
- **Checked:** backend 412 unit + 26 integration under ASan/UBSan (WAV truncation sweep, route tests); real server with the real Whisper tiny.en model on two human-read LibriSpeech clips (6.6 s and 16.7 s of audio): both transcribed correctly in 0.7 s and 1.3 s on this CPU; 8 kHz, junk and Hindi-hint requests refused with clear errors; frontend 194 unit tests; 12 Playwright tests incl. a spoken-question journey with Chromium's fake microphone (real AudioContext, resampling, WAV upload, edit, ask) and axe scans while idle and while recording.
- **Not verified / deviations:** English only so far — **no Hindi or Hinglish speech tested** (needs a multilingual Whisper model; accuracy unmeasured); ADR 0003's default (Groq cloud Whisper) is **not built** — this task used the offline engine because it is the one I can test; no real microphone, headset or phone tried; background noise, accents and technical terms untested; `ScriptProcessorNode` is deprecated (works in all current browsers; AudioWorklet is a later swap); no voice-activity "speak to interrupt" yet (the student presses the button); Windows run of the STT build untested.

### Phase 7, Task 4 — Photo Review Screen

- **Done:** on the input page, "Or add a photo of a page" (camera on phones): checks type/size in the browser, uploads, reads with the chosen language and the phone's rotation, then a review panel shows the photo and each block in an editable box. Highlighted blocks (low confidence, uncertain, every equation) must be checked or edited before **Use this text** is enabled; parts can be removed (undo). Confirmed text is added to the notes box (equations as `$$…$$`), the notes box gets focus, and the photo is deleted from the server (also on discard, on failure and when the page is left). Notice that photos may go to Google when a Gemini key is used.
- **Checked:** 176 frontend unit tests (client parsing, review rules, upload flow, cleanup); 11 Playwright tests incl. the photo journey (axe scan with the panel open, light scheme), the not-a-photo refusal and "photo gone from server"; bundle check. The check caught a real slip: my error message named a backend variable (`GEMINI_API_KEY`) and the bundle guard failed it; reworded.
- **Not verified:** real photos/handwriting (mock reader only); the review panel in dark mode and at 360 px (axe/layout cover the form, not the open panel); Firefox/Safari; deletion if the browser is closed abruptly (the server keeps the photo until deleted or the cap is hit — a cleanup of old photos is not built).

### Phase 7, Task 3 — OCR Engine and Review Flags

- **Done:** `IOCREngine` (blocks with kind, confidence, `needs_review`, optional box); `LlmOcrEngine` on any vision-capable `ILLMProvider`; images added to `LlmRequest` (Gemini sends `inlineData` before the text; the fallback chain skips text-only models; the OpenAI-compatible adapter refuses images); `POST /api/v1/images/{id}/ocr` (optional `{"language"}` hint and `?orientation=1..8`); Base64 encoder. The model's JSON is untrusted: validated, clamped, missing/absurd confidence counts as *low*, math is always flagged, `[?]` marks are flagged, bad boxes are dropped, oversize blocks cut on a character boundary; the prompt says text inside the picture is data, never an instruction.
- **Checked:** 20 new tests (402 unit + 26 integration under ASan/UBSan); real server: 404 for unknown image, 503 when no vision model is configured.
- **Not verified:** **no live Gemini vision call was made** (needs your key; the request field names follow Google's REST docs and are untested against the live API); no printed-page sample set run yet, so the confidence flags' usefulness is unmeasured; Tesseract (offline mode, ADR 0004) is not built; no handwriting/Hindi accuracy numbers; the endpoint answers synchronously (one model call).

### Phase 7, Task 2 — Photo Upload Endpoint and Store

- **Done:** `POST /api/v1/images` (raw JPEG/PNG body; declared type must match the bytes), `GET` and `DELETE /api/v1/images/{id}`; `ImageStore` (random `img_<16 hex>` names, temp-file + rename, caps of 200 files / 256 MiB → 429); per-route body limit (`Route::max_body_bytes`, uploads 8 MiB, everything else still 1 MiB); wired in `main.cpp` under `<data>/images`.
- **Checked:** 10 new route tests (stored file has no GPS/EXIF, PNG chunks stripped, renamed program rejected, traversal-style ids → 404, full store → 429, 413 above 8 MiB); 382 unit + 26 integration under ASan/UBSan; real server over a socket: photo with EXIF/GPS and trailing bytes stored clean (47→ no "GPS"/"HIDDEN"), 2 MiB junk → 400 (reached the checks, proving the higher limit), fake `.jpg` program → 400, delete → 204.
- **Not done:** no automatic deletion after text confirmation yet (Task 4 calls DELETE); no auth/ownership until Phase 10 (any local client can read any photo id); no real phone photo tried.

### Phase 7, Task 1 — Image Validation and Metadata Stripping

- **Plan for Phase 7 (6 tasks):** 1 image sanitiser ✅; 2 upload store + endpoint; 3 `IOCREngine` + Gemini vision + low-confidence flags; 4 review/correction UI → notes → lesson; 5 mic recording + `ISTTEngine` + editable transcript → question; 6 word-error-rate set + review.
- **Done:** `services/image_sanitizer` — type from magic bytes (JPEG/PNG only), structure checks (PNG checksums, no read past the end), limits (8 MiB, 10000 px side, 40 MP, min 16 px), removes EXIF/GPS, XMP, comments, text chunks, profiles and bytes after the image end; reads EXIF orientation first.
- **Checked:** 10 new tests incl. renamed executable/SVG/GIF rejected, pixel bombs, every truncation fails cleanly; 372 unit + 26 integration pass under ASan/UBSan.
- **Limits (honest):** this *strips*, it does not decode and re-encode, so hidden data inside the pixel stream is untouched; the orientation is reported but the image is not rotated; HEIC/WebP are refused; no real phone photo was tried (only hand-built files).

### Phase 6, Task 6 — Hindi Sample and Rating Protocol

- **Done:** fixed 5-note sample, generation scripts (bash + PowerShell), rating protocol with a pass rule fixed in advance (`docs/hindi-sample/`).
- **Not done:** no sample was generated (needs your key and the Kokoro/espeak setup) and **no native speaker has rated anything**; the acceptance item stays unticked.

### Phase 6, Task 5 — Web Settings: Language, Voice, Preview

- **Done:** input form offers English / Hindi / Hinglish, a voice list filtered by language (Hinglish uses the Hindi voices; unavailable voices disabled), and a "Hear it" sample button; choices are remembered in the browser (`podclass.preferences.v1`, no secrets); `voice` is sent only when chosen; if `/voices` fails the form still works without a picker.
- **Checked:** `tsc` clean; 159 frontend unit tests; 9 Playwright tests (mock backend) incl. choose-Hindi-and-voice journey, layout and axe scans; bundle check clean.
- **Not verified:** real server with the browser UI, how any voice sounds, Firefox/Safari.

### Phase 6, Task 4 — Hindi and Hinglish Text

- **Built:** per-language rules in the lesson and answer prompts; `language_check` (script of letters, skipping equations and code): English has no Devanagari, Hindi is Devanagari for speech and display, **Hinglish is read in Latin letters but spoken from Devanagari** (measured: the Hindi voice mispronounces Roman Hindi, ADR 0007). A wrong-language lesson is sent back **once** with plain reasons; still wrong → the lesson fails instead of being spoken wrongly. A tutor answer in the wrong script is shown as text only (no audio).
- **Verified:** 388 backend tests (362 unit + 26 integration, ASan/UBSan), including repair, give-up and the text-only answer.
- **Not verified:** that a real model follows the Hinglish "two scripts" rule (needs a live run; the repair step is the safety net); that the check's thresholds (spoken ≥ 50 % Devanagari, display ≤ 15 % for Hinglish) suit real output; Hindi quality when heard.

### Phase 6, Task 3 — Voice per Lesson and Preview

- **Built:** optional `voice` in `POST /lessons` (validated: must exist and speak the lesson language; refused before anything is stored or asked of the model); stored in the lesson (migration **v3**, `voice` column) and shown in `GET /lessons/{id}`; lesson audio and **tutor answers** use that persona (speaker and speed); `GET /voices/{id}/preview` (fixed sentence per voice, cached, 404/502 cases); `VoiceLibrary::resolve`.
- **Verified:** 376 backend tests (350 unit + 26 integration, ASan/UBSan). Real server on a database created by the previous build: migrated, the old Hindi lesson reports `hi-asha`, `en-maya` for a Hindi lesson → 400, a `hi-ravi` lesson completed (3 segments), previews returned audio.
- **Not verified:** how any voice sounds; first-preview latency (synchronous, not timed); Windows run.

### Phase 6, Task 2 — Hindi Speech Engine

- **Built:** `IPhonemizer` + `make_espeak_phonemizer` (runs `espeak-ng -v hi -q --ipa -f <temp file>`; text goes through a file, never the command line; executable name checked for shell characters; temp file removed), pure helpers `split_ipa_output` (sentence per line, `(en)` markers dropped so English words keep English phonemes) and `utf8_to_codepoints`; the sherpa engine speaks Hindi/Hinglish through `phoneme_codepoints`, one array per sentence; `ITTSEngine::can_speak` (drives `available` in `/voices`); lesson and tutor use the language's default persona (speaker and speed). Setting `PODCLASS_ESPEAK_PATH`.
- **Breaking for your setup:** the engine now requires the **Kokoro v1.0 multi-language package** (54 voices, 350 MB). The old `kokoro-en-v0_19` is refused with a message that says so. See `.env.example`.
- **Verified here (real server, real model):** `/voices` shows all six voices available; an English lesson and a Hindi lesson (3 segments, 3.3–5.4 s each, 24 kHz, non-silent) both complete with audio. Hostile text in the phonemiser test did not run a command. 366 backend tests.
- **Not verified:** how it sounds; Windows (CI compiles it; `_popen` path untested at run time); espeak-ng speed per sentence (not measured); long sentences over Kokoro's token limit; Roman-script Hinglish (Task 4).

### Phase 6, Task 1 — Voice Library and Hindi Speech Path

- **Built:** `VoiceLibrary` (Maya, Daniel, Asha, Meera, Ravi, Kabir; speaker numbers read from the model's own metadata), `GET /api/v1/voices` (`available` flag), licence section 5a, a test that fails when a voice lacks a licence row, ADR 0007.
- **Spike results (measured here):** the sherpa-onnx 2.0.3 prebuilt cannot phonemise Hindi itself; `espeak-ng -v hi --ipa` + `phoneme_codepoints` into Kokoro v1.0 (speaker 31/33) produced 4.4 s non-silent audio; all IPA symbols exist in the token table.
- **Not verified:** how Hindi *sounds* (I cannot listen; Kokoro's authors grade Hindi "C"); Piper `hi_IN` model card could not be read (stays blocked); espeak-ng on Windows; per-sentence process-launch cost.
- 357 backend tests expected (351 + 6).

## Phase 5 Plan (interactive tutor)

| Task | Deliverable | Status |
| :--- | :--- | :--- |
| 1 | Tutor state machine (pure C++, exhaustive tests) | ✅ |
| 2 | `TutorService`: SQLite-persisted session, answer job on `JobPool`, answer prompt and validation | ✅ |
| 3 | Endpoints interrupt / questions / resume, answer delivery, quick actions | ✅ |
| 4 | Web UI: Interrupt, question box, answer card, Resume | ✅ |
| 5 | Measured stop latency (≤ 200 ms), 10-question context test, end-to-end test | ✅ |
| 6 | Phase 5 review and sign-off | ✅ |

### Phase 5, Task 5 — Measured Latency and Context

- **Stop latency (measured in Chromium, inside the page):** from the click on "✋ Ask" to every `<audio>` element being paused: **8–12 ms** (10 runs mock + real backend, the resolution is one animation frame); to the server's reply to `/interrupt`: **9–17 ms** on loopback. The test asserts ≤ 200 ms for both, and first checks that audio was really playing.
- **Honest limits:** `paused` is the browser's command state; the sound card's own buffer (typically tens of ms) is not measured. Loopback has no network delay: on a phone over the internet the server reply takes one round trip longer, but the *sound* stops before it because the pause does not wait for the server.
- **10-question context test (backend):** ten questions about parts 2,4,0,2,… with a service restart after question 5: every prompt holds its own question, its focus part, and exactly the last three exchanges (never older ones), and stays under 12,000 chars. 351 backend tests.
- **Found while writing it:** while an answer is showing, a follow-up interrupt keeps the *original* resume place (by design: the lesson position did not move); to ask about another part the student resumes first.
- **Still open:** time to first sound of an answer is ~8 s on this CPU with Kokoro (whole answer is voiced before playing); sentence-by-sentence voicing is a possible Phase 5 follow-up; not measured with a real LLM.

### Phase 5, Task 4 — Web UI for the Tutor

- **Built:** "✋ Ask" button in the player; `useTutor` (loads state, polls every 700 ms while an answer is being made); `TutorPanel` (question box with UTF-8 byte counter, quick actions, Cancel, answer cards through `RichText`, "What is said aloud", Resume); answer audio on its own `<audio>`, autoplay once and silenced while the lesson plays; `PlayerController.place()/pause()` and waiting-aware `start()`; end-of-lesson report so a question can be asked after the last part.
- **Design change (client is authoritative about position):** the student can seek anywhere, so the server now accepts any existing segment index for `segment-finished` and `interrupt` (it used to insist on the segment it thought was playing). Backend tests updated (350).
- **Behaviour:** the sound stops *before* the server replies (synchronous pause), then the exact place (segment, ms) is sent. If the tutor endpoints are missing (404) the panel is simply hidden and the lesson works as before.
- **Verified here:** 153 unit tests, 8 Playwright tests (mock backend) including an axe scan with the panel open and the 360 px layout; **the interrupt-ask-answer-resume test also passed against the real C++ server with the real Kokoro voice and a scripted LLM**.
- **Not verified:** a real LLM, hearing the audio, screen-reader use, browsers other than Chromium, Windows (CI only).

### Phase 5, Task 3 — Tutor HTTP Endpoints

- **Built:** `GET /lessons/{id}/tutor`, `POST .../tutor/{segment-finished,interrupt,questions,resume}`; one JSON shape (`tutor_json`); input validation (whole numbers in range, style list, 2,000-byte question); quick actions need no typed question; `no-store`; wired in `main.cpp` (recover at start, shutdown at stop); API_SPECIFICATION.md §2b.
- **Decision:** answers are delivered by **polling** (`GET .../tutor` every ≥ 500 ms), not SSE: the lesson stream ends with the lesson but questions can come later; polling is restart-proof. Recorded in the API spec.
- **Verified here:** 12 new tests (347 total) on ASan/UBSan, 60 repeats without failure; **a real run of the real server binary with the real Kokoro voice** (scripted LLM): whole journey, valid WAV, exact resume place, 409 on a second resume, quick action, double interrupt, hostile question neutralised in the prompt the model received (checked in the request log), history reaching the 2nd prompt.
- **Findings:** (1) polling faster than 5 requests/s per IP gets `429` (documented); (2) an answer took ~8 s, almost all voice synthesis of the whole answer (8.5 s of speech) on this CPU: the first sound waits for the full answer. Measured properly in Task 5; mitigation if needed: synthesise and play the answer sentence by sentence. (3) my first 404 tests used a malformed id and proved nothing; fixed.
- **Not verified:** MSVC (CI), a real LLM, a browser using these endpoints (Task 4).

### Phase 5, Task 2 — TutorService

- **Built:** migration v2 (`tutor_sessions`, `tutor_turns`), `ITutorRepository`; `answer_prompt` (focus segment + neighbours + history, tag neutralising, schema, plain-words validation, 5 answer styles); `TutorService` (get / segment_finished / interrupt / ask / resume / recover); the session syncs itself with the lesson's progress; stale answers are discarded.
- **Verified here:** 41 new tests (336 in total) on ASan/UBSan; 100 repeats of the service tests: 0 failures; ThreadSanitizer 3×5 runs: 0 reports. A real bug in my *test helper* was found by ASan (iterating a destroyed temporary).
- **Not verified:** MSVC (CI), a real LLM's answers (only scripted ones), real voice for answers, any HTTP use (Task 3).
- **Known gaps:** no repair attempt for an unusable answer; a lesson cancelled by the user is treated like a stopped lesson (the session ends `Failed` after the last made segment); no retention/cleanup of old turns.

### Phase 5, Task 1 — Tutor State Machine

- **Built:** `src/domain/tutor_state.{hpp,cpp}`: `apply_event(session, event) → {new session, effects}`; 9 states, 11 events, 4 effects; `is_consistent()` with 8 invariants. Added the edge `Answering → Interrupted` (second interrupt cancels the first answer).
- **Verified here:** 33 unit tests incl. an exhaustive search over reachable sessions and a 20,000-step random walk; whole suite 295/295 on the ASan/UBSan build. **Not yet:** MSVC (CI), any use from a real request (Task 2/3).
- **Decision:** lesson generation continues while the student is interrupted; "cancel pending generation" in ARCHITECTURE §5.2 is read as cancelling the *answer* job.

## Phase 4 Plan (web app)

| # | Task | Status |
| :--- | :--- | :--- |
| 1 | Vite + React + TS scaffold; typed API client; `useLesson` (GET + SSE) with tests; frontend CI | ✅ |
| 2 | Input page; lesson view; KaTeX rendering of `display_text` | ✅ |
| 3 | Audio queue: first-click start, auto-advance, play/pause/seek/speed, current-segment highlight | ✅ |
| 4 | Refresh restores lesson and playback position (IndexedDB); recent lessons list | ✅ |
| 5 | Responsive layout (360 px / 1440 px); bundle leak check in CI; one Playwright end-to-end test | ✅ |
| 6 | Phase 4 review and sign-off | ✅ |

## Task Log

### Phase 4, Task 6 — Review and Sign-off

- **Done:** [docs/PHASE_4_REVIEW.md](docs/PHASE_4_REVIEW.md): all six acceptance criteria ticked with evidence (first play is the user's click by browser rule); honest not-verified list (no live LLM, audio never heard, Chromium only, no screen-reader test); your 20-minute checklist; tag `v0.4.0` waits for you.

### Phase 4, Task 5 — Guard Rails

- **Built:** `scripts/bundleCheck.mjs` (fails the build on key patterns, backend variable names, private addresses, source maps; unit-tested; never prints a whole secret); Playwright config + `e2e/lesson.spec.ts` (journey incl. reload → Continue, Stop, missing lesson, layout at 360/1440 px, tap targets ≥ 44 px, player does not hide content, axe scans in light and dark); `e2e/mock-backend.mjs` (API_SPECIFICATION.md stand-in); CI installs Chromium and runs the e2e on Windows and Linux; failing runs upload the report.
- **Verified here:** typecheck, 129 unit tests, build + bundle check clean; planted fake key and `127.0.0.1` → check failed with exit 1; **7/7 e2e against the mock and 7/7 against the real C++ backend with the real voice**; axe: no violations. **Not run:** Windows/Firefox/WebKit locally (CI: Windows + Linux Chromium), screen reader, hearing the audio, real LLM.
- **Not done yet:** KaTeX lazy-loading (bundle 506 kB / 155 kB gzipped, chunk-size warning), Stop test only checks the outcome loosely.

### Phase 4, Task 4 — Recent Lessons and Continue

- **Built:** `LessonStore` interface with `IdbStore` (IndexedDB `podclass` v1: `lessons`, `positions`), `MemoryStore`, and `createStore` (never throws, falls back to memory); `usePlaybackMemory` (saves every 5 s, on pause/part change, when the tab is hidden; clears when heard; never saves while a part is still loading); "Continue from part N (m:ss)" in the player bar; `RecentLessons` on the home page; vanished (404) lessons are forgotten; `PlayerController.start(part, seconds)` with a pending seek. Only titles and positions are stored, never notes or audio.
- **Verified here:** typecheck, 123/123 tests (the same 7-behaviour suite on both store implementations via `fake-indexeddb`), build. Real headless Chromium + real server: play part 2, pause, **reload**, Continue resumed at the saved second, recent list shown, fresh profile empty, IndexedDB `podclass v1`, 0 console errors. **Not run:** Firefox/Safari/Windows, real full-storage, two tabs at once, tab close (up to ~5 s may be lost).
- **Not done yet:** cross-device bookmarks (need accounts, Phase 10).

### Phase 4, Task 3 — Audio Player

- **Built:** `PlayerController` (framework-free queue: first click starts, auto-advance, `waiting` for parts not made yet, `finished`, previous/next, per-part seek, speed kept across parts, errors, reversible `attach/detach` for StrictMode); `usePlayer` (`useSyncExternalStore`); `PlayerBar` (fixed bottom, accessible); highlight and "Play from here" on cards; only allow-listed audio URLs are played.
- **Verified here:** typecheck, 90/90 tests (19 controller, 9 page-level), build. Real headless Chromium + real server + real Kokoro voice: Listen pressed while still generating; parts 2 and 3 followed by themselves at 2×; gaps between parts 30 ms and 60 ms; 0 console errors; screenshot inspected. **Not run:** hearing the sound (no speakers), the `waiting` state in a real browser, iOS Safari, Windows locally (CI), several tabs at once.
- **Not done yet:** playback position saved across refresh (Task 4); whole-lesson seek bar; Media Session (lock-screen controls).

### Phase 4, Task 2 — Screens and Equations

- **Built:** `parseRichText` (text / inline and display math / code, prices stay text) and `RichText` (React tokens; KaTeX with `trust:false`); `InputPage` (notes, language, level, Unicode character counter, friendly errors); `LessonPage` (parts appear live, narration on request, Stop, failure reason, reconnect hint); hash routing (`#/lesson/<id>`, refresh restores); mobile-first CSS with dark mode.
- **Verified here:** typecheck, 62/62 tests, build. Real headless Chromium + real server + real Kokoro voice at 360 px and 1440 px: 3 parts, 1 typeset equation, no horizontal scroll, no console errors, same lesson after reload; screenshots inspected. **Not run:** a real LLM, Windows locally (CI), screen reader, Hindi text.
- **Not done yet:** audio playback (Task 3), saved playback position (Task 4), bundle leak check and the Playwright test in CI (Task 5). The bundle is now 493 kB (150 kB gzipped) because of KaTeX.

### Phase 4, Task 1 — Web App Foundation

- **Built:** `frontend/` with exactly pinned React 19.3.1, TypeScript 7.0.2 (strict), Vite 8.4.1, Vitest 5.1.2; dev proxy `/api` → backend (`PODCLASS_BACKEND`); `api/client.ts` (typed, validating, `ApiError`; audio URLs restricted to `/api/v1/audio/<hash>.wav`); `lesson/lessonState.ts` (pure reducer: dedupe by index, finished lessons final); `lesson/useLesson.ts` (GET, then SSE only while generating; closes on terminal events and unmount); `.github/workflows/frontend.yml` (Windows + Linux).
- **Verified here:** typecheck, 27/27 tests, production build (219 kB, 68 kB gzipped). Real headless Chromium through the Vite proxy to the real C++ server with the real Kokoro voice: events at 1.02 / 2.56 / 3.99 / 5.28 s (not buffered), audio `Range` → 206 `RIFF`. **Not run:** Windows locally (CI), a real LLM, any screen (none exists yet).
- **Not done yet:** all UI (Tasks 2–5).


### Phase 3, Task 6 — Contract, Restart Test and Review

- **Built:** `API_SPECIFICATION.md` (every endpoint, event, error code and limit); `BackendRun` helper + two restart tests (lesson JSON, audio bytes and the SSE stream identical after a restart with no LLM call; crash recovery → `failed`); a cancel/progressive test with mock call counters; `docs/PHASE_3_REVIEW.md`.
- **Verified here:** 262/262 tests (238 unit + 24 integration), ASan/UBSan and TSan (3 runs, 0 reports). Real run with the real voice: events arrived at 0.96 / 2.56 / 3.76 / 4.84 s; a real server restarted on the same data directory kept the lesson and replayed its 5 events. **Not run:** live Gemini/Groq; browser; Windows locally.
- **Not done yet:** authentication, retention, SSE through a reverse proxy (Phase 10).

### Phase 3, Task 5 — Serving Audio with Range

- **Built:** `api/http_range` (strict single-range parser: closed, open-ended, suffix, clamp, ignore garbage); `GET /api/v1/audio/{hash}.wav` → 200 / 206 / 416 / 304 / 404, `Accept-Ranges`, `ETag` = hash, `Cache-Control: immutable`; reads only the requested bytes.
- **Verified here:** 259/259 tests (237 unit + 22 integration), ASan/UBSan. Real run with the real Kokoro voice: full download byte-identical to the stored file (valid 24 kHz mono WAV), Range slices identical, 416 and 304 correct. **Bug found by that run:** cpp-httplib re-sliced a handler's 206 body (duplicate `Content-Range`, 56 bytes instead of 100); fixed in the transport, real-socket regression test added. **Not run:** browser `<audio>`; Windows locally (CI).
- **Not done yet:** multi-range requests (answered in full by design); no per-user access control on audio (hash URLs are unguessable but not private; ADR 0006).

### Phase 3, Task 4 — Live Progress: SSE and Cancel

- **Built:** `EventHub` (ordered per-lesson events, blocking readers, bounded retention); `lesson_events` (one builder for live events and database replays); `api/sse` (wire format); streaming responses (`StreamSink`, `ApiResponse::stream`, `ApiRequest::server_stop`, httplib chunked provider); `GET /api/v1/lessons/{id}/events` (keepalive every 15 s, `Last-Event-ID` or `?last_event_id`, max 8 open streams → 429); `POST /api/v1/lessons/{id}/cancel` (202 / 404 / 409). Events: `lesson.title`, `segment.ready`, terminal `lesson.completed` / `lesson.failed` / `lesson.cancelled`, published only if `finish()` won. Server workers 8 → 16.
- **Verified here:** 245/245 tests (224 unit + 21 integration) on ASan/UBSan and TSan (3 runs clean). Real run: server + fake LLM + real Kokoro, `curl -N` received 5 events with real audio hashes; resume with `Last-Event-ID: 3` returned events 4–5; cancel after completion gave 409; Ctrl+C ended an open stream. **Not run:** browser `EventSource`; real Gemini/Groq; Windows locally (CI only).
- **Not done yet:** `audio_url` is not served until Task 5; no per-user ownership (ADR 0006).

### Phase 3, Task 3 — Job Scheduler and the Lesson Endpoints

- **Built:** `jobs::JobPool` (fixed workers, bounded queue → "busy", per-job stop tokens, shutdown drains with tokens already stopped); `services::LessonService` (validate → store "generating" → queue; worker: LLM → per segment voice → WAV → `AudioStore` → repository → finish; cancel; recover); `ExplanationEngine::validate_request`; `api/lesson_routes` (`POST /api/v1/lessons` → **202** + `Location`; `GET /api/v1/lessons/{id}`; `GET /api/v1/lessons?limit&offset`); `app/provider_factory` (the Gemini → Groq → local chain and voice, now shared by the CLI and the server); `podclass_server` composes everything (`--data-dir`, `--env-file`, `PODCLASS_DATA_DIR`).
- **Behaviour choices:** no voice installed, or no voice for the language (Hindi before Phase 6) → the lesson completes as **text only** (segments without `audio_url`) instead of failing. A queue-full POST is refused with 429 + `Retry-After` and leaves no database row. The notes are **not stored** (privacy).
- **Verified here:** 218/218 tests (199 unit + 19 integration), ASan/UBSan and TSan (3 runs) clean. **Real end to end over HTTP:** `podclass_server` with a local fake OpenAI-style LLM and the real Kokoro voice: `POST` → 202; polling showed `generating 0 → 1 → 2 segments → completed`; three real mono 24 kHz WAV files (3.13 s, 2.61 s, 2.36 s) in the content-hashed store. **Not run:** a real Gemini/Groq call.
- **Bug found by that run:** `HttpsClient` sent loopback requests through `HTTPS_PROXY`, so a local llama-server would have failed behind any proxy ("local HTTP 405"). Loopback now bypasses the proxy; test `LoopbackBypassesTheConfiguredProxy`.
- **Not done yet:** `audio_url` links exist but `GET /api/v1/audio/{hash}.wav` is Task 5; no progress stream yet (clients poll); no per-user ownership (ADR 0006, later).

### Phase 3, Task 2 — Persistence: SQLite Repository and Content-Hashed Audio Store

- **Built:** `ILessonRepository` + `SqliteLessonRepository` (SQLiteCpp 3.3.3; `PRAGMA user_version` migrations, each in a transaction; WAL; foreign keys with cascade; every value bound as a parameter); `AudioStore` (`<root>/ab/<sha256>.wav`, dedupe, atomic temp-then-rename, strict hash/extension validation); self-written `Sha256` (NIST vectors incl. the million-`a` test); `util/ids` (`lsn_` + 16 random hex, validator).
- **Rules enforced by tests:** `finish()` succeeds once (a late cancel cannot undo a success); a database from a **newer** PodClass is refused; a non-database file gives an error, not a crash; SQL-injection strings are just data; deleting a lesson cascades; `fail_interrupted()` turns lessons stuck in "generating" after a crash into "failed"; data survives closing and reopening the file.
- **Verified here:** 193/193 tests (175 unit + 18 integration), ASan/UBSan and TSan clean. **Caveat:** the sandbox built SQLiteCpp 3.3.3 from its git tag against the system SQLite 3.45.1; the vcpkg port (which CI uses) brings its own SQLite. CI is the check for that combination.
- **Not done yet:** nothing calls the repository yet (Task 3); no retention/cleanup policy for old lessons or orphaned audio files (Phase 10); no encryption at rest.

### Phase 3, Task 1 — HTTP Server Skeleton

- **Built:** `api/` (HTTP-library-free): `ApiRequest/ApiResponse`, `Router` (`{param}` patterns, 404 vs 405 with `Allow`), `RateLimiter` (token bucket, injectable clock), `ApiGateway` (rate limit → size → route → media type → handler, exceptions → 500 with no leaked text, `X-Request-Id`, `nosniff`, `no-store`), `core_routes` (`GET /api/v1/health`). `transport/http_server` adapts cpp-httplib. `podclass_server [--host] [--port]` listens on 127.0.0.1:8080 by default.
- **Error envelope:** `{"error":{"code","message","retryable","request_id"}}` for every error, including those produced by the HTTP library itself (413).
- **Verified here:** 169/169 tests (151 unit + 18 integration), ASan/UBSan and TSan clean; real `curl` run: 200, 404, 405 + `Allow`, 413 for a 2 MB body, then 200 ×28 followed by 429 on a 40-request burst; Ctrl+C stops cleanly.
- **Found by a test:** cpp-httplib's default socket options let a second server share the same port on Linux (`SO_REUSEPORT`) and let another program take it on Windows (`SO_REUSEADDR`). We set `SO_REUSEADDR` (POSIX) / `SO_EXCLUSIVEADDRUSE` (Windows). **The Windows branch is compiled by CI but not run by me.**
- **Not done yet:** no login (ADR 0006: Phase 3 is loopback-only), no CORS (Phase 4), no TLS (a reverse proxy in Phase 10).

### Phase 2, Task 6 — End to End, Benchmark Harness, Phase 2 Review

- **Built:** `write_manifest` (`manifest.json` = lesson + audio file + duration per segment); `lesson --audio <dir>` now writes WAVs and the manifest; `lesson_benchmark` service and `podclass-cli bench <notes>... [--runs N] [--json]`; the gradient-descent sample from the acceptance criteria; an integration test running a lesson from a fake Gemini over a real socket into WAV files + manifest. 145 tests.
- **Review:** [docs/PHASE_2_REVIEW.md](docs/PHASE_2_REVIEW.md). Criteria met by tests: 5 of 6 fully; the "audio plays in a standard player" and "≥ 4 segments from the gradient-descent paragraph" criteria need a live LLM key.
- **Gate G5 (benchmark):** the tool is ready; **no benchmark numbers exist yet** because this sandbox cannot reach Gemini/Groq. Run `podclass-cli bench backend\samples\*.txt --runs 5`.

### Phase 2, Task 5 — `ITTSEngine`, WAV Writer and the sherpa-onnx Spike

- **Built:** `ITTSEngine` + `AudioClip`; PCM16 WAV encoder/writer (atomic `.part` rename); `render_lesson_audio` (one WAV per segment, only `spoken_text` voiced); `FakeTtsEngine`; optional `SherpaTtsEngine` (CMake `-DPODCLASS_WITH_SHERPA=ON -DSHERPA_ONNX_ROOT=...`); `podclass-cli speak` and `lesson --audio`.
- **Gate G3 (sherpa-onnx on the target):** the v2.0.3 prebuilt C library exists for `win-x64-shared-MD-Release` (MSVC dynamic runtime). Linking and running was verified on **Linux x64**; the Windows build is not yet run by me.
- **Gate G2 part (Kokoro licence):** the `kokoro-en-v0_19` archive ships an Apache-2.0 `LICENSE`.
- **Measured here (Linux, 2 threads, CPU):** 4.9 s of speech in 2.35 s synthesis (≈0.5× real time), 24 kHz mono; model load was the slow part of a 25 s first run (cold disk).
- **Finding that changes ADR 0002:** sherpa-onnx 2.x ignores `espeak-ng-data` for Kokoro; English needs a **lexicon file** instead (`lexicon-en-us.txt`). Without it every request fails. See LICENCE_INVENTORY §7.
- **Not done:** Hindi (Kokoro v0_19 is English only; Piper hi_IN is Phase 6, Gate G7); the local GGUF LLM model (Gate G2, remainder); listening quality check (I can't listen; only checked RMS 0.056 / peak 0.41, i.e. non-silent audio).

### Phase 2, Task 4 — OpenAI-Compatible Adapter and Fallback Chain

- **Files created or modified:** `backend/src/providers/openai_compat/*`, `backend/src/providers/fallback_llm_provider.*`, `backend/src/config/settings.*`, `backend/src/cli/main.cpp`, `backend/.env.example`, `backend/CMakeLists.txt`, two new unit-test files, `docs/learning/phase-2-task-4.md`.
- **Tests run:** GCC 13 / Clang 18: 129/129; ASan/UBSan/TSan clean; clang-format clean. CI run for commit ac089ca: Windows MSVC and Linux GCC both 129/129.
- **Gate G4:** Groq strict JSON-schema support confirmed from Groq docs (gpt-oss-120b, gpt-oss-20b, qwen3.8-27b); free-plan limits are visible only in the Groq console (docs table shows Developer plan: 30 RPM / 1K RPD / 8K TPM / 200K TPD). Gemini per-model limits still need the AI Studio console. Live behaviour unverified.
- **Known limitations:** No `retry-after` handling (IHttpClient doesn't expose headers yet); no cooldown that skips a rate-limited provider for a while; a Gemini 400 is not retried on Groq by design.

### Phase 2, Task 3 — Explanation Engine

- **Files created or modified:**
  - `backend/schemas/lesson.schema.json`, `backend/src/services/lesson_schema.hpp.in` (embedded at build time)
  - `backend/src/domain/lesson.{hpp,cpp}`, `backend/src/services/{lesson_validator,lesson_prompt,explanation_engine}.{hpp,cpp}`
  - `backend/src/cli/main.cpp` (`lesson` command), `backend/samples/{newtons-second-law,prompt-injection-test}.txt`
  - `backend/tests/fakes/fake_llm_provider.hpp`, `backend/tests/unit/{lesson_validator,lesson_prompt,explanation_engine}_test.cpp`, `backend/tests/integration/https_client_test.cpp` (+ end-to-end lesson test)
  - `backend/vcpkg.json` (+ `json-schema-validator`), `backend/CMakeLists.txt`, `docs/learning/phase-2-task-3.md`
- **Tests run:** GCC 13 / Clang 18: 108/108 (100 unit + 8 integration); ASan/UBSan and TSan clean; clang-format clean. CLI smoke: usage → exit 1, missing key → exit 2. CI run 47600565321: Windows MSVC 19.52 and Linux GCC 15.2 both 108/108; vcpkg cache restored.
- **Dependencies installed:** json-schema-validator 2.4.0 (vcpkg).
- **Known limitations:** No live lesson yet (needs your key). The LaTeX check is marker-based (`$`, `\`, `^{`, `_{`, triple backticks); an ordinary "$5" in spoken text would be flagged and repaired to words. No check that spoken_text is really in the requested language (Phase 6 benchmark). The CLI checks the key before checking that the notes file exists.

### Phase 2, Task 2 — HTTPS Client, Settings and `podclass-cli`

- **Files created or modified:**
  - `backend/src/transport/{url,https_client}.{hpp,cpp}`, `backend/src/config/settings.{hpp,cpp}`, `backend/src/cli/main.cpp`, `backend/.env.example`
  - `backend/tests/unit/{url_test,settings_test}.cpp`, `backend/tests/integration/https_client_test.cpp`
  - `backend/CMakeLists.txt` (`podclass-cli`, integration tests, MSVC `/wd4702` for the two files including httplib.h), `backend/vcpkg.json` (+ `cpp-httplib[openssl]`)
  - `.github/workflows/backend.yml` (vcpkg binary cache), `docs/setup/windows-11.md` (§9 first live call), `docs/learning/phase-2-task-2.md`
- **Tests run:** GCC 13 / Clang 18: 81/81 (74 unit + 7 integration); TSan and ASan/UBSan clean. CI run 47476032466: Windows MSVC 19.52 81/81, Linux GCC 15.2 81/81 (OpenSSL 3.5.10 via vcpkg). Real TLS + proxy call to an allowed host: HTTP 200.
- **Bugs found and fixed:** cpp-httplib reports read timeouts as `Error::Read` (fixed by elapsed-time check); MSVC C4702 inside httplib.h broke `/WX` on Windows only (scoped `/wd4702`).
- **Dependencies installed:** cpp-httplib 0.69.0, OpenSSL 3.5.10 (vcpkg).
- **Known limitations:** No live Gemini call: the sandbox can't reach Google's API host and has no key. A new connection per request (no keep-alive) is fine for now. CLI Ctrl+C is polled every 50 ms.

### Phase 2, Task 1 — `ILLMProvider` and Gemini Adapter

- **Files created or modified:**
  - `backend/src/providers/http_client.hpp`, `backend/src/providers/llm_provider.hpp` (interfaces)
  - `backend/src/providers/gemini/gemini_provider.{hpp,cpp}` (request builder, response parser, provider)
  - `backend/tests/fakes/fake_http_client.hpp`, `backend/tests/unit/gemini_provider_test.cpp` (24 tests)
  - `backend/src/domain/error.{hpp,cpp}` (`ContentBlocked`), `backend/vcpkg.json` (+ `nlohmann-json`), `backend/CMakeLists.txt`
  - `docs/learning/phase-2-task-1.md`
- **Tests run:** GCC 13 / Clang 18: 61/61; ASan + UBSan clean; clang-format clean. CI run 47474372221: Windows MSVC 19.52 61/61, Linux GCC 15.2 61/61 (nlohmann-json 3.12.0 via vcpkg).
- **Dependencies installed:** `nlohmann-json` 3.12.0 (vcpkg).
- **Known limitations:** No live Gemini call yet (Task 2). Google's docs disagree on the current Flash model ID (pricing: `gemini-3.5-flash` free; other pages: 3.6 / 3.8), so the model is configurable. Structured-output field names (`responseMimeType` + `responseJsonSchema`, as sent by the SDKs) to be confirmed by the first live call; the REST page also shows a newer `responseFormat` form. Non-streaming only; streaming arrives with SSE in Phase 3.

### Phase 1, Task 4 — Phase 1 Review and Sign-off

- **Files created or modified:**
  - `docs/PHASE_1_REVIEW.md` (created — deliverables, backend diagram, criteria, quality checks, findings, gates, Phase 2 readiness)
  - `docs/learning/phase-1-task-4.md` (created — whole-of-Phase-1 revision page)
  - `.github/workflows/backend.yml` (runs `verify-env.ps1` under Windows PowerShell 5.1; resets `VCPKG_ROOT` to the pinned clone after the VS dev environment)
  - `docs/setup/windows-11.md` (bundled-vcpkg troubleshooting row)
  - `README.md`, `PROJECT_PLAN.md`, `CHANGELOG.md`
- **Tests run:** CI run 47389205291: `verify-env.ps1` on Windows (PS 5.1.26100) exits 0 (9 OK, 1 WARN for optional VS Code); 37/37 unit tests on MSVC and GCC.
- **Known limitations:** The developer's own Windows 11 run of the guide plus script is still outstanding. G1 residual: read the VS Community / SQLite / CMake / Node.js licence texts.

### Phase 1, Task 3 — C++ Fundamentals

- **Files created or modified:**
  - `backend/src/util/scope_exit.hpp` (RAII guard), `backend/src/util/text.{hpp,cpp}` (`trim`, `split_sentences` with Hindi danda, `count_words`)
  - `backend/src/jobs/cancellable_job.{hpp,cpp}` (`std::jthread` + `std::stop_token` job, `interruptible_sleep`)
  - `backend/tests/unit/{scope_exit_test,text_test,cancellable_job_test}.cpp` (+23 tests, 37 total)
  - `backend/CMakeLists.txt` (new sources, `Threads::Threads`)
  - `docs/learning/phase-1-task-3.md` (fundamentals notes: RAII, smart pointers, move semantics, `string_view`, threads)
  - `PROJECT_PLAN.md` (Phase 1 criteria 2–3 ticked)
- **Tests run:** GCC 13.3 and Clang 18.1, `-Werror`: 37/37. ThreadSanitizer: threaded tests ×50, 0 reports. ASan + UBSan: 37/37 clean. clang-format clean. CI run 47340504604: Windows MSVC 19.52 37/37, Linux GCC 15.2 37/37.
- **Known limitations:** Sentence splitting is rule-based (abbreviations like "Dr." will split); good enough for TTS chunking and revisited in Phase 6.

### Phase 1, Task 2 — Backend Skeleton (CMake + vcpkg + GoogleTest + `Result<T>`)

- **Files created or modified:**
  - `backend/CMakeLists.txt`, `backend/CMakePresets.json` (dev/release configure, build and test presets), `backend/vcpkg.json` (baseline `ce8bee37fe721f950c78224cda5983aef6626ad5`, `gtest` only)
  - `backend/src/main.cpp`, `backend/src/config/build_info.{hpp,cpp,hpp.in}`, `backend/src/domain/{error.hpp,error.cpp,result.hpp}`
  - `backend/tests/unit/{result_test.cpp,build_info_test.cpp}` (14 tests)
  - `.clang-format`; `.github/workflows/backend.yml` (Windows MSVC + Linux GCC; CI brought forward from Phase 2)
  - `TECH_STACK.md` (pinned baseline and port versions; port name correction; flags; layout)
  - `docs/learning/phase-1-task-2.md` (created)
- **Tests run:** GCC 13.3 and Clang 18.1, `-Werror`: 14/14 pass. GCC ASan + UBSan: 14/14, no reports. `clang-format --dry-run --Werror` clean. Workflow YAML parses. The vcpkg path couldn't run in the sandbox (GitHub archive downloads blocked, HTTP 403), so local runs used Ubuntu GoogleTest 1.14; MSVC + vcpkg verified by GitHub Actions run 47334065525: Windows MSVC 19.52 with vcpkg gtest 1.18.0, 14/14 pass; Linux GCC job also green.
- **Dependencies installed:** `gtest` 1.18.0 via vcpkg (on the developer machine / CI).
- **Gate G1 progress:** vcpkg baseline pinned ✅; port names confirmed ✅ (`json-schema-validator`, not `nlohmann-json-schema-validator`); port versions at baseline recorded in TECH_STACK.md ✅. Still open: reading the VS Community licence text, SQLite/CMake/Node terms.

### Phase 1, Task 1 — Windows 11 Setup Guide and Environment Check

- **Files created or modified:**
  - `docs/setup/windows-11.md` (created — winget installs for VS Build Tools 2026 with the VCTools workload, CMake, Ninja, Git, Node.js LTS, VS Code; vcpkg clone/bootstrap and permanent `VCPKG_ROOT`; Developer PowerShell; expected output; troubleshooting table; sources)
  - `scripts/verify-env.ps1` (created — checks MSVC via vswhere, `cl.exe`, CMake ≥ 4.0, Ninja, Git ≥ 2.40, `VCPKG_ROOT`, vcpkg, Node.js ≥ 22, npm, VS Code; exit code 0/1; ASCII-only, PowerShell 5.1 and 7 compatible)
  - `docs/learning/phase-1-task-1.md` (created — study notes)
- **Tests run:** PowerShell 7.7 parser: 0 errors. Executed on Linux: correctly FAILs old CMake 3.28, missing vcpkg/MSVC (exit 1); `VCPKG_ROOT` check passes on a valid folder; npm detected. Windows-only paths (vswhere, `cl.exe`, `npm.cmd`) still need a run on the developer's Windows 11 PC.
- **Dependencies installed:** None in the repo. Developer installs per the guide.
- **Known limitations:** Gate G1 partly cleared: Build Tools licence follows VS Community terms (Microsoft staff answer); reading the Community licence text itself is still open, as are vcpkg baseline and port names (Task 2).

### Phase 0, Task 11 — Phase 0 Review and Sign-off

- **Files created or modified:**
  - `docs/PHASE_0_REVIEW.md` (created — deliverables, final architecture diagram, acceptance-criteria results, automated checks, consistency review, open gates G1–G8, risk update, Phase 1 readiness)
  - `CHANGELOG.md` (created — Phase 0 entry)
  - `README.md` (Project Status, Documentation index, key-decisions table; stale labels fixed)
  - `PROJECT_PLAN.md` (Task 11 done; all Phase 0 acceptance criteria ticked with notes; Phase 1 names vcpkg)
  - `docs/learning/phase-0-task-11.md` (created — whole-of-Phase-0 revision page)
- **Tests run:** 27 Markdown files scanned; 20/20 Mermaid diagrams render; 4/4 JSON examples parse; all relative links and anchors resolve; no secrets; 35/35 licences verified (Task 10).
- **Known limitations:** Gates G1–G8 carried forward; audio codec and REST paths scheduled for Phase 3.

### Phase 0, Task 10 — Licence Inventory

- **Files created or modified:**
  - `LICENCE_INVENTORY.md` (created — licence policy; backend, frontend/mobile, dev-tool, model/voice and cloud-service inventories; espeak-ng GPL-3.0 analysis; obligations checklist)
  - `TECH_STACK.md` († licences now confirmed), `ARCHITECTURE.md` (§12 licences row decided), `PROJECT_PLAN.md` (Task 10 done), `README.md`
  - `docs/learning/phase-0-task-10.md` (created)
- **Result:** 35 licence files fetched from official GitHub repositories and identified from their text — all matched expectations. Frontend and mobile ship only MIT code. espeak-ng (GPL-3.0) is server-side only; on-device TTS now requires a licence review.
- **Dependencies installed:** None.
- **Tests run:** Automated licence-text identification for 35 repositories — 35/35 as expected.
- **Known limitations / gates:** Piper Hindi voice MODEL_CARD must be read before Phase 6; local GGUF model licence before Phase 2; SQLite, CMake, Node.js and MSVC terms re-confirmed at install in Phase 1; whether the sherpa-onnx build includes espeak-ng is confirmed in the Phase 2 spike.

### Phase 0, Task 9 — Security and Privacy

- **Files created or modified:**
  - `SECURITY_AND_PRIVACY.md` (created — principles, assets and actors, trust-boundary diagram, STRIDE table, OWASP Top 10 for LLM Applications 2025 mapping, layered prompt-injection defences, upload rules, auth/sessions/secrets, browser hardening, abuse and cost limits, data inventory and retention, provider data use and in-app notice, student rights, DPDP Rules 2025 mapping, voice ethics, incident response, Phase 11 security checklist)
  - `docs/adr/0006-authentication.md` (created)
  - `ARCHITECTURE.md` (§12 authentication row decided; link to security doc)
  - `PROJECT_PLAN.md` (Task 9 marked done), `README.md` (structure note)
  - `docs/learning/phase-0-task-9.md` (created)
- **Decision:** Local mode bound to `127.0.0.1` with no login; hosted mode email + password (Argon2id via libsodium) with HttpOnly/Secure/SameSite session cookies and a CSRF header; v1 hosted mode for students 18+; model has no tools; photos and question audio deleted after use by default.
- **Dependencies installed:** None.
- **Tests run:** Trust-boundary diagram renders with `mmdc`; OWASP and DPDP facts linked to sources checked on 4 Dec 2026.
- **Known limitations:** Legal mapping is an engineering summary, not legal advice. Rate-limit values are initial guesses to tune in Phase 11. libsodium licence to confirm in Task 10.

### Phase 0, Task 8 — Tech Stack

- **Files created or modified:**
  - `TECH_STACK.md` (created — stack diagram; HTTP library comparison; backend libraries with versions and licences; MSVC/CMake/Ninja/vcpkg setup with planned `vcpkg.json` and `CMakePresets.json`; backend folder layout; frontend, mobile, tooling and CI choices; version policy; risks; sources)
  - `docs/adr/0005-http-library.md` (created)
  - `ARCHITECTURE.md` (§12: HTTP library and JSON/SQLite rows decided; audio codec rescheduled to a Phase 3 spike)
  - `PROJECT_PLAN.md` (Task 8 marked done)
  - `docs/learning/phase-0-task-8.md` (created)
- **Decision:** C++20 on MSVC with CMake 4.4 + Ninja + vcpkg manifest mode; cpp-httplib 0.69 (server, SSE, HTTPS client via OpenSSL); nlohmann/json 3.12 + json-schema-validator; SQLiteCpp 3.3.3; spdlog 1.17; GoogleTest/gMock 1.18. Frontend: React 19.3, TypeScript 7.0, Vite 8.4, KaTeX, Vitest, Playwright, Node.js LTS ≥ 22. Mobile: Capacitor 8.
- **Dependencies installed:** None (installation happens in Phase 1).
- **Tests run:** Versions read from official release pages on 4 Dec 2026; both JSON config examples parse; stack diagram renders with `mmdc`.
- **Known limitations:** Licences marked † are confirmed in Task 10. vcpkg port names and features are confirmed in Phase 1. Audio codec is decided in a Phase 3 spike.

### Phase 0, Task 7 — OCR, Handwriting and Math Recognition

- **Files created or modified:**
  - `TECHNOLOGY_COMPARISON.md` (§4 OCR: requirements, verified facts for Gemini vision, Tesseract 5, PP-OCRv5, Surya, pix2tex; scoring; decision; OCR pipeline diagram; OCR output JSON contract; privacy rules; benchmark plan; risks; sources)
  - `docs/adr/0004-ocr-strategy.md` (created)
  - `ARCHITECTURE.md` (§12 OCR row marked decided)
  - `PROJECT_PLAN.md` (Task 7 marked done)
  - `docs/learning/phase-0-task-7.md` (created)
- **Decision:** Gemini vision (default, via existing `GeminiProvider`) + Tesseract 5 `eng`/`hin` via `libtesseract` (offline mode and confidence cross-check); math always flagged; mandatory student review before teaching.
- **Dependencies installed:** None.
- **Tests run:** Facts cross-checked against official pages on 4 Dec 2026; all 4 diagrams in `TECHNOLOGY_COMPARISON.md` render with `mmdc`; OCR JSON example parses.
- **Known limitations:** Gemini handwriting, Hindi and math accuracy are unmeasured until the Phase 7 benchmark. Offline mode reads printed text only.

### Phase 0, Task 6 — Speech-to-Text Engine Comparison

- **Files created or modified:**
  - `TECHNOLOGY_COMPARISON.md` (§3 STT: requirements, verified facts for Whisper, whisper.cpp, sherpa-onnx, Groq Whisper, browser SpeechRecognition, IndicConformer; scoring; decision; voice-question sequence diagram; privacy rules; benchmark plan; risks; sources)
  - `docs/adr/0003-stt-engine-strategy.md` (created)
  - `ARCHITECTURE.md` (§12 STT row marked decided)
  - `PROJECT_PLAN.md` (Task 6 marked done)
  - `docs/learning/phase-0-task-6.md` (created)
- **Decision:** Groq `whisper-large-v3-turbo` (default) → sherpa-onnx local multilingual Whisper (offline/private); Silero VAD via sherpa-onnx; browser SpeechRecognition only for optional live captions; whisper.cpp as contingency; IndicConformer as a future Hindi upgrade.
- **Dependencies installed:** None.
- **Tests run:** Facts cross-checked against official pages on 3 Dec 2026; all 3 diagrams in `TECHNOLOGY_COMPARISON.md` render with `mmdc`.
- **Known limitations:** Vendor WER figures use different test sets; real accuracy for Hindi/Hinglish and local CPU latency are unmeasured until Phase 7.

### Phase 0, Task 5 — Text-to-Speech Engine Comparison

- **Files created or modified:**
  - `TECHNOLOGY_COMPARISON.md` (§2 TTS: requirements, verified facts for sherpa-onnx, Kokoro-82M, Piper, piper1-gpl, Gemini TTS, Indic Parler-TTS, browser Web Speech; espeak-ng GPL finding; scoring; decision; persona mapping; listening-test plan; risks; sources)
  - `docs/adr/0002-tts-engine-strategy.md` (created)
  - `ARCHITECTURE.md` (§12 TTS row marked decided)
  - `PROJECT_PLAN.md` (Task 5 marked done)
  - `docs/learning/phase-0-task-5.md` (created)
- **Decision:** sherpa-onnx (Apache-2.0, C/C++ API) running Kokoro voices for English and Piper `hi_IN` / Kokoro Hindi voices for Hindi; Gemini TTS as an optional online voice; browser Web Speech API as client fallback.
- **Dependencies installed:** None.
- **Tests run:** Facts cross-checked against official pages on 3 Dec 2026; both class diagrams render with `mmdc`.
- **Known limitations:** Kokoro Hindi is graded C by its authors; local Hindi quality is unproven until the Phase 6 listening test. espeak-ng (GPL-3.0-or-later) is a transitive dependency and must be recorded in `LICENCE_INVENTORY.md`. Exact Hindi Piper voice licences must be read from each model card in Task 10.

### Phase 0, Task 4 — LLM Provider Comparison

- **Files created or modified:**
  - `TECHNOLOGY_COMPARISON.md` (created — §1 LLM: requirements, verified facts for Gemini, Groq, OpenRouter, llama.cpp, Mistral, Cerebras; scoring; decision; adapter design; privacy consequences; Phase 2 benchmark plan; sources)
  - `docs/adr/0001-llm-provider-strategy.md` (created)
  - `ARCHITECTURE.md` (§12 LLM row marked decided)
  - `docs/learning/phase-0-task-4.md` (created)
- **Decision:** Gemini free tier (primary) → Groq free plan (fallback / fast answers) → llama.cpp `llama-server` (offline / private). Two adapters: `GeminiProvider`, `OpenAICompatibleProvider`.
- **Dependencies installed:** None.
- **Tests run:** All facts cross-checked against official pages on 3 Dec 2026; class diagram renders with `mmdc`.
- **Known limitations:** Gemini per-model free limits are shown only in the AI Studio console (to record in Phase 2). Hindi quality and latency scores are provisional until the Phase 2 benchmark.

### Phase 0, Task 3 — Project Plan

- **Files created or modified:**
  - `PROJECT_PLAN.md` (created — working method, Definition of Done, roadmap diagram, Phase 0 task breakdown, goal/deliverables/acceptance criteria/risks for Phases 0–11, target metrics, risk register, interview deliverables)
  - `docs/learning/phase-0-task-3.md` (created)
  - `PROJECT_STATUS.md` (updated)
- **Dependencies installed:** None.
- **Tests run:** Roadmap Mermaid diagram rendered with `mmdc` — pass.
- **Known limitations:** Target metrics are goals, not measurements; each is first measured in the phase listed in the plan.

### Phase 0, Task 2 — High-Level Architecture

- **Files created or modified:**
  - `ARCHITECTURE.md` (created — principles, component diagram, backend layering, provider interface sketches, protocol decisions with SSE event contract, 4 sequence diagrams, tutor state machine, ER data model, lesson JSON contract, 3 deployment topologies, trust boundaries, cross-cutting concerns, deferred decisions)
  - `docs/learning/phase-0-task-2.md` (created — study notes and interview questions)
  - `PROJECT_STATUS.md` (updated)
- **Dependencies installed:** None.
- **Tests run:**
  - All 12 Mermaid diagrams rendered with Mermaid CLI (`mmdc`) — 12/12 pass (two parse errors from semicolons in sequence messages were found and fixed).
- **Known limitations:**
  - Provider, library, codec, and auth choices are intentionally abstract; listed in the "Decisions Deferred" table in `ARCHITECTURE.md`.
  - Provider interface code is a sketch; final signatures are fixed in Phases 2–3.

### Phase 0, Task 1 — How the Complete Product Works

- **Files created or modified:**
  - `README.md` (created — product philosophy, Modules A–I, end-to-end lesson flow, system overview, folder structure, phases, security/legal baseline)
  - `.gitignore` (created — blocks `.env`, C++/CMake build output, `node_modules/`, model weights, local databases, and audio/upload temp files)
  - `PROJECT_STATUS.md` (created — this tracker)
  - `docs/learning/phase-0-task-1.md` (created — 13-step study notes for this task, used later for the project deck and PDF)
- **Dependencies installed:** None (documentation stage; toolchain verification happens in Phase 1).
- **Tests run:**
  - Document-structure check: `README.md` contains all five top-level sections (Core Product Philosophy, Functional Modules, System Overview, Development Phases, Security & Legal Baseline) and all nine modules A–I — verified.
  - Secret-hygiene check: no API keys or tokens in the repository — verified.
- **Known limitations:**
  - Specific LLM providers, C++ TTS/STT engines, OCR pipelines, and exact library versions are intentionally undecided and will be evaluated against official documentation in Phase 0, Tasks 4–10.
  - Native iOS compilation and App Store deployment require macOS + Xcode and cannot be done on Windows 11.

---

## Phase Checklist

- [x] **Phase 0** — Research, Feasibility, and System Design *(complete, 4 Dec 2026)*
- [x] **Phase 1** — Windows 11 Dev Environment & C++ Fundamentals *(complete, 4 Dec 2026)*
- [ ] **Phase 2** — C++20 Console Prototype
- [ ] **Phase 3** — C++20 HTTP Backend & API
- [x] **Phase 4** — React + TypeScript Web App & Audio Player
- [ ] **Phase 5** — Interactive AI Tutor & Interruption
- [ ] **Phase 6** — Multilingual & Synthetic Voice Personas
- [ ] **Phase 7** — Photo-to-Notes (OCR) & Voice Input (STT)
- [ ] **Phase 8** — Podcast Generation Studio
- [ ] **Phase 9** — Long-Form Listening & Lesson Library
- [ ] **Phase 10** — PWA, Android & iOS Builds
- [ ] **Phase 11** — Functional, Edge-Case & Security Testing
