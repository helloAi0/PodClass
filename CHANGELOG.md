# Changelog

All notable changes to PodClass. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Version tags start at `v0.2.0` with the Phase 2 prototype (see [PROJECT_PLAN.md](PROJECT_PLAN.md)).

## [Unreleased]

### Phase 9 — Long-Form Listening & Library (in progress)

- Task 1: `DELETE /lessons/{id}` and `/podcasts/{id}` remove rows, tutor answers and audio files; shared files (same hash) are kept while another item uses them. 482 unit tests.

### Phase 8 — Podcast Studio (complete, two criteria partly proven)

- Task 7: Phase 8 review ([docs/PHASE_8_REVIEW.md](docs/PHASE_8_REVIEW.md)).
- Task 6: acceptance runs on the real server with real voices (6 episodes, 1-10 min, 2-3 hosts): pace measured 197-206 wpm, so words-per-minute set to 200; turns stream, three distinct pitches, edit re-voices only the edited turn. Hand-written scripts, English only. Tool: `docs/podcast-sample/measure_podcast.py`.
- Task 5: web podcast studio (`#/podcast`): create, edit script, choose voices, voicing progress, player with speaker highlight, download. 221 unit + 16 browser tests; main journey also passed against the real server.
- Task 4: voicing — `POST /podcasts/{id}/render`, per-host voices, 400 ms pauses, one episode WAV, `podcast.turn.ready` events, reuse of unchanged turns, migration v5. Words-per-minute recalibrated 150 -> 180 from a real Kokoro measurement. 475 unit tests.
- Task 3: podcast storage (migration v4), `PodcastService`, endpoints to create, read, list, edit script, change voices, cancel, delete. 456 unit tests.
- Task 2: podcast prompt and generation engine (one repair attempt, word budget, injection-safe). Tested with a fake model only.
- Task 1: podcast domain (presenter / expert / student roles), script validator (spoken words only, no filler, presenter opens and closes), host voice assignment, new `en-eli` voice. 429 unit tests.

### Phase 7 — Photos and Voice Input (complete, one criterion open)

- Task 6: WER set and first measurement (6.5 %, English only), Phase 7 review.

- Task 5: spoken questions: `/api/v1/stt`, offline Whisper engine, browser recorder, editable transcript. 412 backend / 194 frontend unit tests, 12 e2e.
- Task 4: photo review screen (check highlighted parts before use, photo deleted after). 176 frontend unit, 11 e2e tests.
- Task 3: OCR engine (Gemini vision), review flags, `POST /api/v1/images/{id}/ocr`, images in LLM requests. 402 unit tests; no live vision call yet.
- Task 2: photo upload endpoint (POST/GET/DELETE /api/v1/images), random-name store, per-route body limit. 382 unit tests.
- Task 1: image sanitiser (magic bytes, limits, structure checks, EXIF/GPS and trailing data removed). 372 unit tests.

### Phase 6 — Languages and Voices (complete, two criteria open)

- Task 7: Phase 6 review; 2 of 5 criteria met, 2 half, rating open.
- Task 6: fixed 5-lesson Hindi sample, scripts and native-speaker rating protocol (rating pending).
- Task 5: web language/voice picker with sample playback, remembered choices. 159 frontend unit, 9 e2e tests.
- Task 4: Hindi and Hinglish prompt rules, script checks with one repair attempt, text-only tutor answers in the wrong script. 388 backend tests.
- Task 3: voice per lesson (stored, validated, used by lessons and tutor answers), voice preview endpoint, schema v3. 376 backend tests.
- Task 2: Hindi speech (Kokoro v1.0 multi-language + espeak-ng as a separate program), `can_speak`, default persona per language; requires the 54-voice package. 366 backend tests.
- Task 1: voice library of six original personas, `GET /api/v1/voices`, licence rows (5a) enforced by a test, ADR 0007 (Hindi via Kokoro multi-language + espeak-ng as a separate process).

### Phase 5 — Interactive Tutor (complete)

- Phase 5 Task 1: tutor state machine as a pure function (`apply_event`), 9 states, effects returned not performed, invariants + exhaustive and random-walk tests. 295 backend tests.
- Phase 5 Task 2: `TutorService` with persisted sessions and turns (schema v2), answer prompt with injection defence, answer jobs on the job pool, stale-answer discard, crash recovery. 336 backend tests.
- Phase 5 Task 3: tutor HTTP endpoints (state, segment-finished, interrupt, questions, resume), one JSON shape, quick actions, answer delivery by polling, API spec section 2b, real-socket tests. 347 backend tests.

- Phase 5 Task 4: tutor web UI (Ask button, question box, quick actions, answer cards with audio, Resume at the exact second); the server now trusts the client's position after seeking; mock backend and e2e cover the journey. 350 backend, 153 frontend unit, 8 e2e tests.

- Phase 5 Task 5: measured stop latency in the browser (8–12 ms to silence, asserted ≤ 200 ms), 10-question context test with restart. 351 backend tests.

- Phase 5 Task 6: `docs/PHASE_5_REVIEW.md`; criteria ticked (one half-verified), domain coverage 94.5 %.

### Phase 4 — Web App (complete)

- Phase 4 Task 1: `frontend/` (React 19.3.1, TypeScript 7.0.2, Vite 8.4.1, Vitest); typed validating API client; `lessonReducer`; `useLesson` hook (GET + Server-Sent Events); frontend CI on Windows and Linux. 27 tests.
- Phase 4 Task 2: input page, lesson view, `parseRichText` + KaTeX `RichText`, hash routing, mobile-first CSS. 62 tests.
- Phase 4 Task 3: `PlayerController`, `usePlayer`, `PlayerBar`; first-click start, auto-advance, waiting for unfinished parts, seek, speed, highlight. 90 tests.
- Phase 4 Task 4: `LessonStore` (IndexedDB + memory fallback), `usePlaybackMemory`, "Continue from part N", `RecentLessons`, `fake-indexeddb` tests. 123 tests.
- Phase 4 Task 5: bundle leak check in the build; Playwright end-to-end tests (mock and real backend); layout and axe accessibility checks; CI runs them on Windows and Linux. 129 unit + 7 e2e tests.
- Phase 4 Task 6: `docs/PHASE_4_REVIEW.md` (acceptance criteria with evidence, not-verified list, user checklist); Phase 4 criteria ticked in the plan.

### Phase 2 — C++20 Console Prototype (in progress)

#### Added
- `ILLMProvider` and `IHttpClient` interfaces; `GeminiProvider` with structured JSON output, HTTP-status → `ErrorCode` mapping, safety-block and truncation handling.
- `ErrorCode::ContentBlocked`; `nlohmann-json` dependency; `FakeHttpClient` test double. 61 unit tests.
- `HttpsClient` (cpp-httplib + OpenSSL) with proxy support, OS certificate store, and socket-level cancellation; `parse_url` / `parse_proxy`.
- Settings from the environment and `.env` (`.env.example`); `podclass-cli config | ask [--json]` with Ctrl+C cancel.
- Integration tests against a local server; CI vcpkg binary cache. 81 tests.
- Explanation Engine: lesson JSON Schema (embedded at build), schema + teaching-rule validation, `<source_material>` tag neutralisation, one repair attempt, 20,000-character limit counted in Unicode characters; `podclass-cli lesson`; sample notes incl. a prompt-injection sample. 108 tests.
- `OpenAiCompatProvider` (Groq, OpenRouter, llama-server) with strict-schema adaptation; `FallbackLlmProvider`; `GROQ_API_KEY` / local LLM settings. 129 tests.

- `ITTSEngine`, `AudioClip`, PCM16 WAV writer, `render_lesson_audio`, `FakeTtsEngine`; optional sherpa-onnx/Kokoro adapter (`PODCLASS_WITH_SHERPA`); `podclass-cli speak` and `lesson --audio`; `PODCLASS_TTS_MODEL_DIR` / `PODCLASS_TTS_LEXICON`. 139 tests.

- `manifest.json` per lesson; `podclass-cli lesson --audio`, `podclass-cli bench`; `lesson_benchmark` service; gradient-descent sample; notes-to-audio integration test. 145 tests.

- Phase 3 Task 1: `podclass_server` with router, gateway (413/415/429 and a uniform JSON error envelope), `GET /api/v1/health`; `RateLimiter`; `HttpServer`. 169 tests.

- Phase 3 Task 2: `SqliteLessonRepository` with migrations, `AudioStore` (content-hashed), `Sha256`, lesson ids; `sqlitecpp` dependency. 193 tests.

- Phase 3 Task 3: `JobPool`, `LessonService`, `POST/GET /api/v1/lessons`, shared provider factory, `podclass_server` composition (data dir, voice, LLM chain). 218 tests.

- Phase 3 Task 4: Server-Sent Events `GET /api/v1/lessons/{id}/events` with `Last-Event-ID` resume and database replay; `POST /api/v1/lessons/{id}/cancel`; `EventHub`; streaming responses in the API layer and transport. 245 tests.

- Phase 3 Task 5: `GET /api/v1/audio/{hash}.wav` with `Range` (206/416), `ETag`/304 and immutable caching; `parse_range`. 259 tests.

- Phase 3 Task 6: `API_SPECIFICATION.md`; restart-persistence and cancel/progressive tests; `docs/PHASE_3_REVIEW.md`. 262 tests.

#### Fixed
- A 206 response built by a handler was sliced a second time by cpp-httplib (wrong `Content-Range`).
- Loopback requests (local llama-server) no longer go through `HTTPS_PROXY`.
- Read timeouts were reported as connection errors (cpp-httplib uses `Error::Read`).
- MSVC C4702 from `httplib.h` failed the Windows build under `/WX`.

### Phase 1 — Windows 11 Development Environment & C++ Fundamentals (completed 2026-12-04)

#### Added
- Windows 11 setup guide (`docs/setup/windows-11.md`): winget installs, vcpkg with `VCPKG_ROOT`, Developer PowerShell, troubleshooting.
- `scripts/verify-env.ps1`: checks the whole toolchain and exits 0 or 1.
- `backend/` C++20 skeleton: CMake presets, vcpkg manifest pinned to baseline `ce8bee37`, `podclass_core` library, `podclass_server` executable.
- `Result<T>` / `Error` / `ErrorCode` for error handling without exceptions, with 14 GoogleTest unit tests.
- `.clang-format` and GitHub Actions CI (Windows MSVC + Linux GCC).
- `ScopeExit` RAII guard; `text::trim`, `text::split_sentences` (English, Hindi danda, Hinglish), `text::count_words`.
- `jobs::CancellableJob` (`std::jthread` + `std::stop_token`) and `jobs::interruptible_sleep`: the basis of interrupt handling. 37 unit tests in total.

- Phase 1 review and sign-off (`docs/PHASE_1_REVIEW.md`); `verify-env.ps1` runs in Windows CI.

#### Fixed
- TECH_STACK.md: vcpkg port name is `json-schema-validator`.
- CI: reset `VCPKG_ROOT` after the VS developer environment overrides it with the bundled vcpkg.

### Phase 0 — Research, Feasibility, and System Design (completed 2026-12-04)

#### Added
- Product overview (`README.md`) with Modules A–I and the end-to-end lesson flow.
- System architecture (`ARCHITECTURE.md`): components, REST + Server-Sent Events protocol design, sequence diagrams, tutor state machine, data model, lesson JSON contract, three deployment topologies, trust boundaries.
- Project plan (`PROJECT_PLAN.md`) with acceptance criteria for Phases 0–11, target metrics and a risk register.
- Technology comparison (`TECHNOLOGY_COMPARISON.md`) for LLM, TTS, STT and OCR, with verified sources.
- Tech stack (`TECH_STACK.md`): C++20/MSVC, CMake + vcpkg, cpp-httplib, nlohmann/json, SQLiteCpp, spdlog, GoogleTest; React, TypeScript, Vite, Capacitor.
- Security and privacy (`SECURITY_AND_PRIVACY.md`): STRIDE and OWASP LLM Top 10 threat model, upload rules, auth, cost limits, retention, DPDP Rules 2025 mapping.
- Licence inventory (`LICENCE_INVENTORY.md`) with 35 licences verified from source.
- Architecture Decision Records 0001–0006 (`docs/adr/`).
- Study notes and interview questions for every task (`docs/learning/`).
- Phase 0 review and sign-off (`docs/PHASE_0_REVIEW.md`).
- Baseline `.gitignore` blocking secrets, build output, model weights, databases and audio.
