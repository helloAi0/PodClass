# Phase 3, Task 6 — The Contract, the Restart Test and the Phase Review

## 1. The concept — "Prove the promises, then write them down"

A backend is only useful if other people (the web app, you in an interview) can rely on it. Three things make it reliable: a **written contract** (`API_SPECIFICATION.md`), **tests that restart the whole system** to prove persistence, and an honest **review** that lists what is and is not verified.

## 2. The architecture

No new runtime code. A test helper `BackendRun` builds the *entire* stack (SQLite file, audio store, hub, service, routes, real HTTP server on a free port) over a data directory; destroying it is "stopping the server". Two runs on one directory = a restart.

## 3. The workflow of the restart test

1. Run 1: `POST` a lesson, read the whole event stream, `GET` the lesson, download the audio. Keep all three.
2. Destroy run 1 (server stopped, database closed).
3. Run 2 on the same directory with a fake LLM that has **no scripted answers**: any LLM call would fail the test.
4. Compare: lesson JSON, audio bytes and the SSE stream must be **identical**; the stream now comes from the database replay, not from memory.
5. Second test: a row left `generating` (a "crash") becomes `failed` at start-up (`recover()`), and its stream ends with `lesson.failed`.

## 4. The technology

Plain gtest, real sockets (`httplib::Client`), a unique temp directory per test (process id + counter) so parallel `ctest -j` runs cannot collide (a flaky test found in Task 4 taught this).

## 5. Folder and files

`API_SPECIFICATION.md`, `docs/PHASE_3_REVIEW.md`, `backend/tests/integration/persistence_test.cpp`, plus a cancel/progressive test in `tests/unit/lesson_events_test.cpp`.

## 6. Complete code

In the repository. The heart of the cancel test: a TTS that voices segment 0 and then blocks on segment 1 until stopped, so the test can observe the lesson **mid-way** (first segment visible, lesson not closed), cancel it, and assert on counters:

```cpp
EXPECT_EQ(segments, 1);               // no further segments
EXPECT_EQ(tts->calls.load(), 2);      // no further TTS calls
EXPECT_EQ(llm->requests.size(), 1U);  // no further LLM calls
```

## 7. Important code explained

- Persistence is tested at the **API level** (JSON, bytes, stream), not by peeking into tables; that is what a client depends on.
- The SSE replay equality (`replay == live_stream`) is the proof that event ids and payloads are a pure function of stored data. That is what makes `Last-Event-ID` resume safe across restarts.
- `API_SPECIFICATION.md` was written **after** the code and then checked against it; two statements were wrong on first draft (list `limit` is rejected, not clamped), which shows why the spec is reviewed against the implementation.

## 8. Run it

```powershell
cd backend
ctest --preset dev                                  # 262 tests
ctest --preset dev -R Persistence --output-on-failure
```

## 9. Expected output

`100% tests passed out of 262`. Real run (Linux sandbox, real Kokoro voice) with a client timing the events: `lesson.title` 0.96 s, `segment.ready` 2.56 s / 3.76 s / 4.84 s, `lesson.completed` 4.84 s. After stopping and starting the real server on the same data directory: the lesson was still `completed` with 3 segments and the stream replayed 5 events.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| Persistence test fails on Windows with "file in use" | A connection or stream is still open; the helper stops the server before the service and closes the database last |
| Flaky parallel tests | Never share a fixed temp directory name between tests |
| Spec and server disagree | Fix whichever is wrong, and add a test for the sentence in the spec |

## 11. Test the feature

`Persistence.ALessonItsAudioAndItsEventHistorySurviveARestart`, `Persistence.ALessonInterruptedByACrashIsMarkedFailedAfterRestart`, `LessonEvents.TheFirstSegmentIsPublishedBeforeTheLessonIsFinishedAndCancelStopsEverything`.

## 12. How it connects to the next module

**Phase 4 — Web app:** a React + TypeScript client (Vite) that pastes notes, calls `POST /lessons`, listens with `EventSource`, plays segments through `<audio>` and renders LaTeX. It is generated against `API_SPECIFICATION.md`; the browser never sees an API key. Node.js LTS is needed on Windows.

## 13. GitHub workflow

Commit: `docs(phase-3): API specification, restart-persistence tests and Phase 3 review`, pushed to `main`; tag `v0.3.0` only after you confirm the review checklist.

---

### Interview questions

1. *How do you prove data survives a restart?* → Run the whole stack twice on one directory and compare API-visible results, with the LLM disabled in run 2.
2. *Why compare the replayed event stream with the live one?* → Resume by `Last-Event-ID` is only correct if ids and payloads derive from stored data.
3. *How do you verify "cancel stops provider calls"?* → Counters on mocks: a TTS that blocks mid-lesson, cancel, then assert call counts.
4. *Why write the spec after the code and review it?* → The spec is a promise to clients; reviewing it against reality found wrong sentences.
