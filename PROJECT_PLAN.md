# PodClass Project Plan

Phased roadmap from research to a tested, multi-platform release. Each phase has a **goal**, **deliverables**, **acceptance criteria** (how we prove it is done), and **risks**. A phase is complete only when every acceptance criterion is checked and recorded in [PROJECT_STATUS.md](PROJECT_STATUS.md).

Related: [README.md](README.md) (what) · [ARCHITECTURE.md](ARCHITECTURE.md) (how)

---

## 1. Working Method

Every task follows the same **13-step teaching format** so the project doubles as a study guide:

1. Explain the concept · 2. Explain the architecture · 3. Explain the workflow · 4. Explain the required technology · 5. Show the exact folder and file · 6. Give complete code · 7. Explain the important code · 8. Run the project · 9. Show expected output · 10. Debug common problems · 11. Test the feature · 12. Explain how it connects to the next module · 13. GitHub workflow

**Per-task outputs:** the code/docs themselves, a study note in `docs/learning/phase-N-task-M.md`, and an updated `PROJECT_STATUS.md`.

**Git conventions**

| Item | Convention |
| :--- | :--- |
| Branches | `phase-N/<short-topic>` — one branch and pull request per phase (or per large feature) |
| Commits | [Conventional Commits](https://www.conventionalcommits.org/): `docs(phase-0): …`, `feat(backend): …`, `fix(frontend): …`, `test(tutor): …` |
| Merging | PR reviewed, CI green (from Phase 2), then merged to `main` |
| Releases | Tag `v0.N.0` at the end of each phase from Phase 2 onwards; notes in `CHANGELOG.md` |

**Definition of Done (applies to every task)**

- [ ] Builds/renders without errors on the target platform
- [ ] Tests for the feature exist and pass (from Phase 2)
- [ ] No secrets, model weights, or personal data committed
- [ ] Study note written; `PROJECT_STATUS.md` updated
- [ ] Any claim about a library, version, licence, or benchmark is backed by an official source or a local measurement

---

## 2. Roadmap Overview

```mermaid
flowchart LR
    P0["P0<br/>Research &<br/>Design"] --> P1["P1<br/>Dev Env &<br/>C++ Basics"] --> P2["P2<br/>Console<br/>Prototype"] --> P3["P3<br/>HTTP<br/>Backend"] --> P4["P4<br/>Web App &<br/>Player"] --> P5["P5<br/>Interactive<br/>Tutor"]
    P5 --> P6["P6<br/>Multilingual<br/>& Voices"] --> P7["P7<br/>OCR &<br/>STT"] --> P8["P8<br/>Podcast<br/>Studio"] --> P9["P9<br/>Long-Form &<br/>Library"] --> P10["P10<br/>PWA, Android,<br/>iOS"] --> P11["P11<br/>Full<br/>Testing"]
```

| Phase | Milestone | Modules delivered | Release tag |
| :--- | :--- | :--- | :--- |
| 0 | Design signed off | — | — |
| 1 | Toolchain verified | — | — |
| 2 | Text in → spoken lesson out (console) | A (core) | `v0.2.0` |
| 3 | Same pipeline over HTTP + SSE | A | `v0.3.0` |
| 4 | Browser MVP | A | `v0.4.0` |
| 5 | Interrupt / ask / resume | B | `v0.5.0` |
| 6 | Hindi/Hinglish + voice personas | C, D | `v0.6.0` |
| 7 | Photo notes + spoken questions | E, F | `v0.7.0` |
| 8 | 2–3 host podcasts | G | `v0.8.0` |
| 9 | 20+ minute sessions + library | H, I | `v0.9.0` |
| 10 | Installable on web, Android, iOS | all | `v0.10.0` |
| 11 | Release candidate | all | `v1.0.0` |

**MVP line:** Phases 0–5 produce a usable product (paste notes → interruptible spoken lesson in the browser). Phases 6–11 add breadth and polish.

---

## 3. Phase Details

### Phase 0 — Research, Feasibility, and System Design

**Goal:** Decide *what* to build and *with what*, using verified sources, before writing application code.

| Task | Deliverable | Status |
| :--- | :--- | :--- |
| 1 | `README.md`, `.gitignore`, `PROJECT_STATUS.md` — product overview | ✅ Done |
| 2 | `ARCHITECTURE.md` — components, protocols, flows, data model, deployment | ✅ Done |
| 3 | `PROJECT_PLAN.md` — this roadmap | ✅ Done |
| 4 | LLM provider comparison (cloud free tiers + optional local runtime) → `TECHNOLOGY_COMPARISON.md` §LLM | ✅ Done |
| 5 | Text-to-speech engine comparison (quality, Hindi support, C++ integration, licence) → §TTS | ✅ Done |
| 6 | Speech-to-text engine comparison → §STT | ✅ Done |
| 7 | OCR / handwriting / math recognition comparison → §OCR | ✅ Done |
| 8 | C++ library selection (HTTP+SSE server, HTTP client, JSON, SQLite, testing, logging) + frontend stack → `TECH_STACK.md` | ✅ Done |
| 9 | Threat model and data-handling rules → `SECURITY_AND_PRIVACY.md` | ✅ Done |
| 10 | Software, model, and voice licences → `LICENCE_INVENTORY.md` | ✅ Done |
| 11 | Phase 0 review: resolve every row in ARCHITECTURE.md §12 "Decisions Deferred" | ✅ Done — see `docs/PHASE_0_REVIEW.md` |

**Acceptance criteria**

- [x] Every Phase 0 document exists and is linked from `README.md`
- [x] Each chosen library/engine/provider has: version, official source link, licence, Windows/MSVC compatibility note *(sherpa-onnx, Tesseract and the local GGUF model are pinned in the phase that first uses them)*
- [x] At least one **free** option is chosen for LLM, TTS, STT, and OCR
- [x] Every row of ARCHITECTURE.md §12 has a decision and a reason *(audio codec and exact REST paths are deliberately scheduled for Phase 3)*
- [x] No chosen model or voice has a licence that forbids the intended use *(Piper Hindi voice and local GGUF model are gated until their licences are read)*

**Risks:** Free-tier limits change without notice → design depends on the `ILLMProvider` interface, not a vendor; keep ≥ 2 candidates per category.

---

### Phase 1 — Windows 11 Development Environment & C++ Fundamentals

**Goal:** A reproducible toolchain and enough modern C++ to build the backend confidently.

**Deliverables**
- Setup guide `docs/setup/windows-11.md`: Visual Studio Build Tools (MSVC), CMake, Ninja, Git, vcpkg (TECH_STACK.md), Node.js LTS, VS Code
- `scripts/verify-env.ps1` — prints versions and fails if anything is missing
- `backend/` CMake skeleton building a "hello" executable and one unit test
- C++ fundamentals notes: RAII, smart pointers, `std::string_view`, `std::optional`/`std::expected`-style results, move semantics, threads and `std::jthread`/`std::stop_token`

**Acceptance criteria**
- [x] `scripts/verify-env.ps1` exits 0 on a clean Windows 11 machine after following the guide *(exits 0 on the Windows CI runner; developer-PC run pending — see docs/PHASE_1_REVIEW.md)*
- [x] `cmake --preset dev` + `cmake --build` + `ctest` all pass *(Windows MSVC CI + Linux GCC CI)*
- [x] Compiler set to C++20 with warnings as errors (`/W4 /WX` on MSVC)

**Risks:** PATH and multiple-compiler conflicts on Windows → use the "Developer PowerShell for VS" and CMake presets.

---

### Phase 2 — C++20 Console Prototype

**Goal:** Prove the core idea end to end with no UI: notes in → structured lesson → audio file out.

**Deliverables**
- `podclass-cli` executable: `podclass-cli --input notes.txt --level undergrad --voice <id> --out lesson/`
- `ILLMProvider` + first cloud adapter; `ITTSEngine` + first local adapter
- Explanation Engine: prompt template, lesson JSON schema, validation + one repair attempt
- Writes `lesson.json` and one audio file per segment
- Unit tests with mock providers; GitHub Actions CI (Windows runner) building and testing

**Acceptance criteria**
- [ ] Given a sample gradient-descent paragraph, produces ≥ 4 segments with valid `display_text` and `spoken_text`
- [ ] LaTeX never appears in any `spoken_text` (test asserts no `\`, `$`, `^`, `_` sequences)
- [ ] Each segment's audio file plays in a standard player
- [ ] Malformed LLM JSON is repaired or produces a clear error, never a crash (tested with mock)
- [ ] API key read only from environment; missing key gives a clear message
- [ ] CI green

**Risks:** LLM returns invalid JSON → schema validation + repair prompt + tests with deliberately broken fixtures.

---

### Phase 3 — C++20 HTTP Backend & REST/Streaming API

**Goal:** Expose the Phase 2 pipeline as the HTTP + SSE API from ARCHITECTURE.md §4.

**Deliverables**
- `podclass-server` with API Gateway, Job Scheduler (worker pool + cancellation tokens), Event Stream Hub
- Endpoints: create lesson, lesson events (SSE), get lesson, get segment audio (Range), cancel, health
- SQLite repository + migrations; content-hashed audio store
- `API_SPECIFICATION.md` with request/response examples
- Integration tests hitting the running server

**Acceptance criteria**
- [x] `curl -N` on the events endpoint shows `segment.ready` events arriving one by one
- [x] First `segment.ready` arrives before the lesson is fully generated (progressive delivery)
- [x] Cancel stops the job: no further events and no further provider calls (verified with mock call counter)
- [x] Oversized body → 413; wrong content type → 415; rate limit → 429 with error envelope
- [x] Audio endpoint supports `Range` (206 Partial Content)
- [x] Server restart keeps saved lessons

**Risks:** SSE buffered by proxies → document headers, test through a local reverse proxy in Phase 10.

---

### Phase 4 — React + TypeScript Web Application & Audio Player

**Goal:** A browser MVP for Module A.

**Deliverables**
- `frontend/` (React + TypeScript + Vite): input page, lesson view with transcript and rendered `display_text` (math rendering), segment audio queue, play/pause/seek/speed
- Typed API client and SSE hook; IndexedDB cache for progress
- Component tests and one end-to-end browser test

**Acceptance criteria**
- [x] Paste text → first audio starts playing automatically while later segments still load *(first play is the user's click, per the browser rule above)*
- [x] Current segment highlighted in sync with audio
- [x] Equations render visually; narration speaks them in words
- [x] Refresh restores lesson and playback position
- [x] No API keys or provider URLs in the built JS bundle (`dist/` grep check in CI)
- [x] Usable at 360 px width (mobile) and 1440 px (desktop)

**Risks:** Browser autoplay rules → first playback is user-initiated; queue continues after that.

---

### Phase 5 — Real-Time Interactive AI Tutor & Interruption

**Goal:** Module B — interrupt, ask, get a context-aware answer, resume.

**Deliverables**
- Tutor State Machine (ARCHITECTURE.md §6) in C++ with persisted state
- Endpoints: interrupt, ask question, resume; `answer.ready` SSE event
- Quick actions: "simpler", "deeper/math proof", "numerical example", "quiz me"
- UI: Interrupt button, question box, answer card, Resume button

**Acceptance criteria**
- [x] Audio stops within 200 ms of pressing Interrupt (measured in browser)
- [~] Answer references the interrupted segment's content (checked on a fixed test set of 10 questions) — prompt level verified, model level needs a real LLM
- [x] Resume continues within ±0.5 s of the interrupt point
- [x] Interrupting twice quickly cancels the first answer job (no duplicate answers)
- [x] Every state transition is covered by a unit test; invalid transitions are rejected

**Risks:** Context window grows with long sessions → keep the current segment, neighbours, and a rolling summary of history.

---

### Phase 6 — Multilingual Explanations & Synthetic Voice Personas

**Goal:** Modules C and D — independent input/explanation/voice language; original voice personas.

**Deliverables**
- Language parameters through prompts and TTS; English, Hindi, Hinglish first
- Voice library: persona metadata (name, language, speed, pitch, engine, licence) + preview
- Settings UI for language and voice

**Acceptance criteria**
- [ ] English notes → Hindi explanation, spoken by a Hindi voice *(pipeline proven with a scripted LLM; real-LLM run open, see PHASE_6_REVIEW)*
- [ ] Hinglish mode produces Roman-script Hindi with English technical terms
- [x] Every voice in the library has a licence entry in `LICENCE_INVENTORY.md` permitting this use
- [x] No voice imitates a real, identifiable person
- [ ] A native speaker rates a fixed 5-lesson sample "understandable" for Hindi (recorded in test log)

**Risks:** Weak Hindi TTS quality in free engines → identified in Phase 0 Task 5; browser voices as fallback.

---

### Phase 7 — Photo-to-Notes (OCR) & Voice Input (STT)

**Goal:** Modules E and F.

**Deliverables**
- Upload/capture endpoint with full validation (magic bytes, size, dimensions, EXIF strip, random filename)
- `IOCREngine` adapter returning regions with confidence; correction UI highlighting low-confidence regions
- Mic recording → `ISTTEngine` transcription → editable transcript → question flow

**Acceptance criteria**
- [ ] Printed-page sample set: text extracted and reviewable; low-confidence regions highlighted *(built and tested with scripted readers; no real OCR run yet, see PHASE_7_REVIEW)*
- [x] Renamed non-image file (e.g. `.exe` → `.jpg`) is rejected
- [x] Uploaded images have no GPS/EXIF data in storage
- [x] Spoken English question → transcript shown → editable → answered aloud
- [x] Measured word error rate recorded on a small fixed audio set

**Risks:** Handwriting and math OCR are hard → always require user confirmation before teaching.

---

### Phase 8 — Multi-Host Podcast Generation Studio

**Goal:** Module G.

**Deliverables**
- Script generation for 2 or 3 hosts (Presenter, Expert, Curious Student) as JSON turns
- Script editor UI; per-speaker voice selection
- Rendering: per-turn TTS, short pauses, concatenation into one downloadable episode

**Acceptance criteria**
- [ ] 2-host and 3-host episodes generate with distinct voices per speaker
- [ ] Edits to the script appear in the rendered audio
- [ ] Episode downloads and plays in a standard player; length within ±10 % of the target
- [ ] Turns stream to the UI as they render (`podcast.turn.ready`)

**Risks:** Repetitive or shallow dialogue → prompt includes role goals and a "no filler" rule; user can edit before rendering.

---

### Phase 9 — Long-Form Listening & Lesson Library

**Goal:** Modules H and I.

**Deliverables**
- Long-Form Planner: topic-aware chunking; generate chunk *n+1* while chunk *n* plays
- Library: saved lessons, podcasts, transcripts, bookmarks, search, delete
- Progress sync between local cache and server

**Acceptance criteria**
- [ ] A 20+ minute session plays without gaps longer than 2 s between chunks
- [ ] Closing the tab mid-session and reopening resumes at the saved position
- [ ] Bookmarks jump to the exact segment and offset
- [ ] Deleting a lesson removes its segments, audio files, and bookmarks

**Risks:** Free-tier rate limits during long generation → pacing, caching, and backoff.

---

### Phase 10 — PWA, Android & iOS Build Configuration

**Goal:** Installable apps from the same frontend; hosted backend (ARCHITECTURE.md §9.2–9.3).

**Deliverables**
- PWA manifest, service worker, offline playback of cached lessons
- Capacitor Android project built on Windows; iOS project + build documentation (macOS required)
- Containerised backend, reverse proxy config (TLS, SSE buffering off), deployment guide

**Acceptance criteria**
- [ ] PWA installs on desktop Chrome/Edge and Android; cached lessons play offline
- [ ] Android debug APK installs and completes the Phase 5 flow on a real device
- [ ] iOS build steps documented and marked "requires macOS + Xcode"; verified if a Mac is available
- [ ] Mobile builds contain no API keys (APK inspected)
- [ ] SSE works through the reverse proxy

**Risks:** Background audio and mic permissions differ per platform → use Capacitor plugins and test on real devices.

---

### Phase 11 — Functional, Edge-Case & Security Testing

**Goal:** Release confidence.

**Deliverables**
- Test plan and logs in `docs/testing/`
- Edge cases: empty input, huge input, mixed scripts, emoji, malformed LaTeX, network loss mid-stream, provider outage, rapid repeated interrupts
- Security checks: prompt-injection test set, upload fuzzing, rate-limit tests, dependency vulnerability scan, secret scan
- Accessibility pass (keyboard, screen reader labels, contrast)

**Acceptance criteria**
- [ ] All Phase 2–10 acceptance criteria re-run and passing
- [ ] Prompt-injection set: uploaded text cannot change system behaviour or leak the system prompt
- [ ] No high/critical findings open in dependency or secret scans
- [ ] Known limitations documented in README
- [ ] `v1.0.0` tagged with `CHANGELOG.md`

---

## 4. Target Metrics

These targets are **goals to measure against**, not verified results. Actual numbers are recorded in `docs/testing/` when measured.

| Metric | Target | First measured in |
| :--- | :--- | :--- |
| Time to first audio (Topology A, short input) | ≤ 8 s | Phase 3 |
| Interrupt → audio stopped | ≤ 200 ms | Phase 5 |
| Interrupt → answer audio starts | ≤ 10 s | Phase 5 |
| Gap between long-form chunks | ≤ 2 s | Phase 9 |
| Backend unit test coverage of domain layer | ≥ 80 % lines | Phase 5 |
| Secrets in client bundles / mobile packages | 0 | Phase 4, 10 |

---

## 5. Risk Register

| # | Risk | Likelihood | Impact | Mitigation |
| :--- | :--- | :--- | :--- | :--- |
| R1 | Free LLM tier limits or terms change | High | High | `ILLMProvider` abstraction; ≥ 2 providers; caching; optional local model |
| R2 | Poor Hindi/Hinglish TTS quality in free engines | Medium | Medium | Evaluate in Task 5; browser voice fallback; native-speaker check |
| R3 | LLM output not valid JSON / hallucinated facts | High | Medium | Schema validation + repair; ground answers in source text; "verify" disclaimer |
| R4 | C++ library lacks SSE or is awkward on MSVC | Medium | Medium | Verify in Task 8 with a spike before committing |
| R5 | Model/voice licence forbids intended use | Low | High | `LICENCE_INVENTORY.md` gate before any model is added |
| R6 | Prompt injection via uploaded notes | Medium | High | Data/instruction separation, output schema, injection test set |
| R7 | iOS build needs macOS | Certain | Low | Documented; Web/PWA covers iOS users meanwhile |
| R8 | Scope too large for one developer | High | High | MVP line after Phase 5; later modules optional |

---

## 6. Interview Deliverables (end of project)

- Slide deck explaining the product, architecture, key decisions, and lessons learned
- PDF study guide compiled from `docs/learning/` notes
- Demo script: paste → listen → interrupt → ask → resume → podcast
