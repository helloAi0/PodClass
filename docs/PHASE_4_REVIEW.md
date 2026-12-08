# Phase 4 Review and Sign-off

- **Phase:** 4 — React + TypeScript Web Application & Audio Player (Module A in the browser)
- **Review date:** 8 December 2026
- **Result:** ✅ **Complete, with open live-run items** (below). Phase 5 (Photo-to-Notes) may start; the app already talks to the real backend.

Paste notes → parts appear one by one → press Listen → they play in order, highlighted, with seek and speed → reload and Continue where you stopped.

## 1. What Phase 4 produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | Vite + React 19 + strict TypeScript 7 foundation, validating API client (`ApiError`, `audioUrl()` allow-list), CI on Windows + Linux | [task-1](learning/phase-4-task-1.md) |
| 2 | Input page, lesson page, SSE hook (`useLesson`), pure `lessonReducer`, safe rich text with KaTeX (`trust:false`) | [task-2](learning/phase-4-task-2.md) |
| 3 | `PlayerController` (one `<audio>`, auto-advance, waiting, seek, speed), `PlayerBar` | [task-3](learning/phase-4-task-3.md) |
| 4 | IndexedDB storage (titles + positions only), playback memory, Recent lessons, Continue | [task-4](learning/phase-4-task-4.md) |
| 5 | Bundle leak check in the build, Playwright end-to-end tests, layout and axe checks | [task-5](learning/phase-4-task-5.md) |
| 6 | This review | [task-6](learning/phase-4-task-6.md) |

## 2. The system today

```mermaid
flowchart LR
    U["User"] --> IP["InputPage"] -->|POST /lessons| API["api/client.ts<br/>validates every reply"]
    API --> LP["LessonPage"]
    LP --> UL["useLesson<br/>GET, then SSE while generating"] --> RED["lessonReducer<br/>dedupe · final states"]
    RED --> RT["RichText<br/>text · KaTeX · code"]
    RED --> PC["PlayerController<br/>one audio element"] --> PB["PlayerBar"]
    PC --> PM["usePlaybackMemory"] --> ST[("IndexedDB<br/>titles, positions")]
    ST --> RL["RecentLessons"]
    UL -. "/api proxy" .-> BE["C++ backend"]
    PC -. "/api/v1/audio/hash.wav" .-> BE
```

## 3. Acceptance criteria (PROJECT_PLAN.md, Phase 4)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| Paste text → first audio starts while later segments still load | ✅ with the planned caveat | Browsers forbid autoplay, so the **first** play is the user's click on *Listen* (documented risk). After it the queue continues by itself and waits (`waiting`) for parts not made yet: `PlayerController` unit tests and the e2e journey (mock parts arrive every 250 ms, playback runs into part 2). |
| Current segment highlighted in sync with audio | ✅ | e2e: the playing card is marked current and moves to part 2; unit tests for the controller state |
| Equations render visually; narration speaks them in words | ✅ (split) | Display: KaTeX output asserted in the e2e journey and in `RichText` tests. Spoken words come from the backend's `spoken_text` (Phase 2 validation); the browser plays that audio. I have not listened to it. |
| Refresh restores lesson and playback position | ✅ | e2e: pause in part 2 → reload → *Continue* → resumes in part 2; unit tests for the store and memory hook; works with `MemoryStore` if IndexedDB is blocked |
| No API keys or provider URLs in the built JS bundle (grep check in CI) | ✅ | `scripts/bundleCheck.mjs` runs inside `npm run build` (so in CI); proven to fail on a planted fake key and `127.0.0.1`; `dist/` contained none |
| Usable at 360 px and 1440 px | ✅ | e2e: no sideways scroll, controls ≥ 44 px, last card not hidden by the player, on both widths; axe: 0 violations in light and dark |
| Component tests and one end-to-end browser test (deliverable) | ✅ | 129 unit/component tests; 7 Playwright tests |

## 4. Test and quality status

- Frontend: typecheck (strict), 129 unit tests, production build, bundle check, 7 e2e tests. All of it ran in CI on **Windows and Linux** (commit `b7ce3d6`, green).
- The same 7 e2e tests also pass against the **real C++ backend with the real Kokoro voice** (my sandbox run), not only the mock.
- Backend: unchanged in this phase (262 tests; green).
- Bundle size: one JS file, 505 kB raw / about 150 kB gzipped (KaTeX is most of it) plus KaTeX fonts loaded on demand by CSS.

## 5. Bugs the real runs found (not the first unit tests)

1. React StrictMode mounts twice → two `<audio>` elements. Fix: `attach`/`detach` on the controller.
2. Saved position was written while duration was still 0 → skip saving until metadata is known.
3. A fixed player bar covered the last card (found by the layout e2e) → padding for the bar.
4. CI: the workflow file had invalid YAML (a `: ` in a step name), then `vite preview` listened on `localhost` while the check used `127.0.0.1` (fixed with `--host 127.0.0.1`).

Lesson, again: the check that matters is the one that runs where the user runs it. Two of these four were found only by CI.

## 6. Gates and open items

| Item | Status |
| :--- | :--- |
| G2 local GGUF model + licence | ❌ still open |
| Authentication, per-user ownership | Phase 10; **keep the backend and dev server on loopback** |
| KaTeX lazy-loading (smaller first load) | optional optimisation, not done |
| Reverse proxy / SSE buffering, retention of old lessons | Phase 10 |
| PWA install, service worker, Capacitor wrapper | Phase 10/11 (the web app is not yet installable) |

## 7. Honest list of what is NOT verified

1. No live Gemini/Groq call: the e2e used a scripted LLM, so real lesson quality and **time to first audio** (target ≤ 8 s) are unmeasured.
2. Nobody has **heard** the audio (voice quality, how equations sound). Only duration and valid WAVs were checked.
3. Browsers: only Chromium was automated. Firefox, Safari/iOS, Android Chrome are untested (iOS builds need macOS + Xcode anyway).
4. Screen reader and keyboard-only use were not tested by a human; axe covers only machine-detectable problems.
5. Windows was exercised by CI only (unit + e2e on Chromium), never by me by hand.
6. Long lessons (hundreds of parts), slow networks and a dropped SSE connection mid-lesson are covered by unit tests only, not by a browser run.
7. Hindi text renders (tested) but there is no Hindi speech until Phase 6.

## 8. Your checklist (about 20 minutes)

1. `cd frontend; npm ci; npm test; npm run build; npx playwright install chromium; npm run test:e2e` → expect 129 tests, a clean bundle check, 7 e2e tests.
2. Run the backend with your key (`backend\.env`, see [phase-3-task-4](learning/phase-3-task-4.md) §8) and the app (`npm run dev`, open http://localhost:5173). Paste real notes with an equation.
3. Press **Listen** and **listen**: Is the voice acceptable? Is the equation read sensibly? Tell me the time from pressing *Create* to the first sound.
4. Reload mid-lesson → *Continue*. Open it on your phone (same Wi-Fi only if you deliberately expose the dev server; there is no login yet).
5. Try keyboard only (Tab, Space/Enter) and tell me anything unreachable.

## 9. Risks carried into Phase 5

- Interrupt needs audio to stop within 200 ms: the controller pauses synchronously, but the measurement in a real browser is still to do.
- The tutor adds new SSE events (`answer.ready`) and state: the reducer must stay the single place that applies events.
- Photos are untrusted input (prompt injection inside images): treated strictly as data, as in the standing rules.
- No authentication yet; image upload makes that gap more serious (Phase 10).

## 10. Tag

`v0.4.0` after you confirm §8 (`v0.2.0` and `v0.3.0` are still waiting for your confirmations).
