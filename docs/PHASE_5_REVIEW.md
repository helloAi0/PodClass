# Phase 5 Review and Sign-off

- **Phase:** 5 — Real-Time Interactive AI Tutor & Interruption (Module B)
- **Review date:** 9 December 2026
- **Result:** ✅ **Complete, with open live-run items** (§7). Two planned deliverables were changed on purpose (§3). Phase 6 may start.

Press ✋ Ask while the lesson plays → the sound stops → ask (typed or a quick action) → read and hear the answer → Resume at the same second.

## 1. What Phase 5 produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | Tutor state machine as a pure function (`apply_event`), 9 states, effects returned not performed | [task-1](learning/phase-5-task-1.md) |
| 2 | `TutorService`: SQLite-persisted sessions and turns (schema v2), answer prompt with injection defence, answer jobs on the pool, stale-answer discard, crash recovery | [task-2](learning/phase-5-task-2.md) |
| 3 | HTTP endpoints (state, segment-finished, interrupt, questions, resume), one JSON shape, quick actions, answers by polling | [task-3](learning/phase-5-task-3.md) |
| 4 | Web UI: Ask button, question box, quick actions, answer cards with audio, Resume | [task-4](learning/phase-5-task-4.md) |
| 5 | Measured stop latency, 10-question context test | [task-5](learning/phase-5-task-5.md) |
| 6 | This review | [task-6](learning/phase-5-task-6.md) |

## 2. The system today

```mermaid
flowchart LR
    PB["✋ Ask"] --> LP["LessonPage"] --> PC["PlayerController<br/>pause() first, synchronously"]
    LP --> UT["useTutor<br/>poll 700 ms while answering"] -->|"/tutor/*"| R["tutor_routes"]
    R --> TS["TutorService<br/>one mutex: load-apply-save"]
    TS --> SM["apply_event<br/>pure state machine"]
    TS --> DB[("SQLite<br/>tutor_sessions, tutor_turns")]
    TS --> JP["JobPool: answer job"] --> LLM["LLM: JSON display/spoken"] --> TTS["TTS (optional)"]
    LP --> TP["TutorPanel + AnswerAudio"]
```

## 3. Acceptance criteria (PROJECT_PLAN.md, Phase 5)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| Audio stops within 200 ms of Interrupt (measured in browser) | ✅ | Chromium, measured in the page: **8–12 ms** click→all audio paused, 9–17 ms click→server reply (mock and real backend, 10 runs); the e2e test asserts ≤ 200 ms. Limit: sound-card buffer not measured; loopback has no network delay (the pause never waits for the network). |
| Answer references the interrupted segment (fixed set of 10 questions) | ⚠️ **half** | Verified: for 10 questions about different parts (with a restart) the prompt holds the right focus part, the question and exactly the last 3 exchanges. **Not verified:** that a real model *uses* the part in its answer. That needs a real LLM; run the checklist (§8). |
| Resume continues within ±0.5 s of the interrupt point | ✅ with caveat | The place is stored in milliseconds and returned exactly (service, HTTP and real-server tests); the UI test checks `currentTime` is set to it (4.5 s → 4.5 s). Real WAV seek accuracy in the browser was not separately measured. |
| Interrupting twice quickly cancels the first answer job (no duplicate) | ✅ | Service test (first answer cancelled, only the second played), stale `AnswerReady` ignored, late answer of a job that ignores the stop discarded; real-server run: double interrupt. |
| Every state transition covered by a unit test; invalid transitions rejected | ✅ | Exhaustive test over every (state, event) pair + random walks checking `is_consistent`; domain `.cpp` line coverage **94.5 %** (225/238, unit tests only; target ≥ 80 %). |

Planned deliverables changed on purpose:

| Plan said | Built | Why |
| :--- | :--- | :--- |
| `answer.ready` SSE event | **Polling** `GET .../tutor` every ≥ 500 ms (UI: 700 ms) | The lesson event stream ends with the lesson but questions can come later; state lives in SQLite so polling survives refresh and restart. Costs up to ~0.7 s extra. Recorded in the API spec; an SSE stream can be added without changing the JSON. |
| "rolling summary of history" | Last 3 Q&A (≤ 600 chars each) + the focus part (≤ 3000) + neighbours (≤ 1000) + after the lesson a digest (≤ 700 per part) | Bounded and testable without another LLM call; a model-written summary can be added if long sessions need it. |

Target table: **Interrupt → answer audio starts ≤ 10 s**: the real run took ~8 s with Kokoro on this CPU, but with a *scripted* LLM; a real LLM adds its own seconds. **Not met or unmet — unmeasured.**

## 4. Test and quality status

- Backend: 351 tests (ASan/UBSan clean; TSan repeats clean for the service tests); CI green on Windows (MSVC `/W4 /WX`) and Linux (GCC `-Werror`).
- Frontend: strict typecheck, 153 unit tests, build + bundle check, 8 Playwright tests incl. axe with the panel open and 360 px layout; CI green on Windows and Linux (commit `3b4d529`).
- Real run: the journey also passed against the real C++ server with the real Kokoro voice and a scripted LLM.

## 5. Bugs and design corrections found by real runs

1. Polling at 100 ms got `429` from the gateway → poll ≥ 500 ms (documented).
2. The first server rule ("interrupt must name the playing segment") broke as soon as a student seeked → **the client is authoritative about position**; server accepts any existing segment.
3. My first latency check "measured" 0.0 ms because it found no `<audio>` elements (`[].every()` is true) → remembers played elements, asserts something was playing first.
4. A follow-up interrupt during an answer keeps the old resume place (by design); test and docs corrected instead of the code.
5. Test-only: ASan stack-use-after-scope in a helper, malformed ids in 404 tests that proved nothing, ADL clash `apply`/`std::apply`.

## 6. Security and privacy checks

- Questions, lesson text and history are **data**: each in its own tag block with the tag neutralised (a hostile question tried to close its block; test and real-run request log show it stayed inside).
- Answer text is shown as text (an `<img onerror>` test); audio URLs outside `/api/v1/audio/` are never played; provider error text is not shown to the student.
- No key reaches the browser (bundle check unchanged and passing).

## 7. Honest list of what is NOT verified

1. **No real LLM call** for answers: answer quality, whether it uses the interrupted part, and answer latency are unmeasured.
2. Nobody has **heard** the answer audio or the voice.
3. First sound of an answer ≈ 8 s on this CPU (whole answer voiced before playing); sentence-by-sentence voicing is not built.
4. Chromium only; no Firefox/Safari/Android; Windows via CI only; no screen-reader test.
5. **No authentication** (Phase 10): keep the server on loopback. Anyone who can reach it can read and write any lesson's tutor session.
6. No retry when the model returns an unusable answer (the turn fails; the student asks again). A user-cancelled lesson is treated like a failed one by the tutor.
7. Gate G2 (local GGUF model) is still open. Tags `v0.2.0`, `v0.3.0`, `v0.4.0` still await your confirmation.

## 8. Your checklist (about 20 minutes)

1. `cd backend; ctest` and `cd frontend; npm ci; npm test; npm run build; npm run test:e2e` → expect 351 / 153 / bundle check passed / 8 e2e.
2. Run backend + app with your key. Create a lesson, press Listen, press **✋ Ask** at some moment and ask about *that* sentence. Tell me: did the answer refer to what was just said? How long until you heard it?
3. Try the four quick actions and **Resume**: does it continue at the same second?
4. Keyboard only: Tab to ✋ Ask, type, Ask, Resume — anything unreachable?
