# Phase 5, Task 5 — Measured Stop Latency and Ten-Question Context

## 1. Concept
Two promises of the tutor must be *measured*, not assumed: (a) the sound stops within 200 ms of the tap; (b) after many questions the tutor still knows which part the student was on and what was said recently, without the prompt growing forever.

## 2. Architecture
No new component. A browser test measures the UI; a service test drives `TutorService` with a scripted LLM that records every prompt.

## 3. Workflow
```
Playwright: capture-phase click listener → t0; requestAnimationFrame loop → all audio paused → t1
            fetch wrapper → time the /interrupt reply arrives
gtest: for n in 1..10: resume → interrupt(new part) → ask → wait → inspect prompt n
```

## 4. Technology
`performance.now()` inside the page (no Playwright round-trip noise), `HTMLMediaElement.prototype.play` hook to find the player's `<audio>` (it is not in the DOM), a scripted `FakeLlmProvider`.

## 5. Files
`frontend/e2e/lesson.spec.ts` (journey test), `backend/tests/unit/tutor_service_test.cpp` (`TenQuestionsInARow…`).

## 6. Complete code
In the repository.

## 7. Important code explained
- **A first version "measured" 0.0 ms** because it searched `document.querySelectorAll("audio")`, found nothing, and `[].every(...)` is `true`. The test now remembers every played element and first asserts something was really playing. A measurement that cannot fail is not a measurement.
- **Context test:** the prompt for question *n* must contain question and answer *n−3…n−1* and not *1…n−4*; the focus part must be the one the student stopped on; size < 12,000 characters. A restart after question 5 proves the history comes from SQLite, not memory.
- **Discovery:** an interrupt while an answer is showing keeps the old resume place; the test resumes first.

## 8. Run
```powershell
cd frontend; npm run build; npx playwright test -g "interrupt, ask"     # prints "measured: …"
cd backend; ctest --preset dev -R TutorService
```

## 9. Expected output
`measured: click to silence ~10 ms, click to server reply ~15 ms`; all backend tests pass.

## 10. Debug common problems
- Silence time ≥ 200 ms: something awaits the server before pausing (the pause must be synchronous).
- Context test fails on "older question present": `history_turns` or the history query changed.

## 11. Test
Above. Numbers: 8–12 ms to silence, 9–17 ms to server reply (loopback, Chromium).

## 12. Connection to next module
Task 6 reviews Phase 5 against its acceptance criteria and lists what is not verified (real LLM, hearing the audio, first-sound time ~8 s).

## 13. GitHub workflow
Commit `Phase 5 Task 5: measured latency and context test` on `main`; CI on Windows and Linux.
