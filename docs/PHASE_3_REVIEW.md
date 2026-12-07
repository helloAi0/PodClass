# Phase 3 Review and Sign-off

- **Phase:** 3 — C++20 HTTP Backend & REST/Streaming API
- **Review date:** 7 December 2026
- **Result:** ✅ **Complete, with open live-run items** (below). Phase 4 (the web app) may start; it can already develop against [API_SPECIFICATION.md](../API_SPECIFICATION.md).

Notes in → `POST` → live events → audio you can seek, over HTTP, surviving a restart.

## 1. What Phase 3 produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | `podclass_server`: router, gateway (limits, rate limit, error envelope), health, `HttpServer` | [task-1](learning/phase-3-task-1.md) |
| 2 | SQLite repository + migrations; content-hashed `AudioStore`; SHA-256; ids | [task-2](learning/phase-3-task-2.md) |
| 3 | `JobPool`, `LessonService`, `POST/GET /lessons`, provider factory | [task-3](learning/phase-3-task-3.md) |
| 4 | `EventHub`, SSE `…/events` with resume, `…/cancel`, streaming responses | [task-4](learning/phase-3-task-4.md) |
| 5 | `GET /audio/{hash}.wav` with `Range`, `ETag`, `304`, `416` | [task-5](learning/phase-3-task-5.md) |
| 6 | `API_SPECIFICATION.md`, restart-persistence tests, cancel/progressive test, this review | [task-6](learning/phase-3-task-6.md) |

## 2. The system today

```mermaid
flowchart LR
    C["Client<br/>curl / EventSource / audio"] --> H["HttpServer<br/>(only file using httplib)"]
    H --> G["ApiGateway<br/>rate limit · 413 · 415 · errors"]
    G --> R["Router"]
    R --> L["lesson_routes"]
    R --> A["audio_routes<br/>Range / ETag"]
    L --> S["LessonService"]
    S --> P["JobPool<br/>workers · stop tokens"]
    P --> E["ExplanationEngine → LLM chain"]
    P --> T["ITTSEngine (Kokoro)"]
    S --> DB[("SQLite")]
    S --> AS[("AudioStore<br/>sha256.wav")]
    S --> EH["EventHub"] --> L
    DB -. "replay after restart" .-> L
```

## 3. Acceptance criteria (PROJECT_PLAN.md, Phase 3)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| `curl -N` on the events endpoint shows `segment.ready` arriving one by one | ✅ | Real server + real Kokoro voice, timestamps of events seen by a client: `lesson.title` 0.96 s, `segment.ready` 2.56 s / 3.76 s / 4.84 s, `lesson.completed` 4.84 s |
| First `segment.ready` arrives before the lesson is fully generated | ✅ | Same run (segment 1 at 2.56 s, end at 4.84 s) and the unit test `TheFirstSegmentIsPublishedBeforeTheLessonIsFinished...` (segment 0 visible while segment 1 is still being voiced). **Caveat:** with a real LLM the *whole* lesson text is generated before the first voice starts, so the first audio waits for the LLM; the fake LLM here answers instantly. |
| Cancel stops the job: no further events, no further provider calls | ✅ | Same test: after cancel there is exactly one `segment.ready`, the last event is `lesson.cancelled`, TTS calls stay at 2 and LLM calls at 1 (mock counters) |
| Oversized body → 413; wrong content type → 415; rate limit → 429 with the error envelope | ✅ | `ApiGateway.OversizedBodyIs413`, `WrongContentTypeIs415...`, `RateLimitGives429WithRetryAfterPerClient` |
| Audio endpoint supports `Range` (206) | ✅ | `AudioRoutes.*`, `HttpRange.*`, real-socket test, and a real run: slice byte-identical to the file |
| Server restart keeps saved lessons | ✅ | `Persistence.ALessonItsAudioAndItsEventHistorySurviveARestart` (lesson JSON, audio bytes and the whole event stream identical after a restart; no LLM call) and `...InterruptedByACrashIsMarkedFailed...`; also a real server stopped and restarted on the same directory |
| `API_SPECIFICATION.md` with examples | ✅ | [API_SPECIFICATION.md](../API_SPECIFICATION.md) |
| Integration tests hitting the running server | ✅ | 24 integration tests over real sockets |

## 4. Test and quality status

262 tests (238 unit + 24 integration) pass on a plain+ASan/UBSan build and on ThreadSanitizer (3 runs, 0 reports). CI (Windows MSVC `/W4 /WX`, Linux GCC) was green at every pushed commit; the final commit of this review is checked the same way.

## 5. Bugs the real runs found (not the unit tests)

1. Loopback requests went through `HTTPS_PROXY` (local llama-server would have failed behind a proxy).
2. cpp-httplib sliced an already-ranged 206 body a second time (duplicate `Content-Range`).
3. CI: the server never exits, so the old "run the binary" step hung; and it exits 2 without an LLM configured.

Lesson: keep at least one test that goes through the real transport and one real run per task.

## 6. Gates and open items

| Item | Status |
| :--- | :--- |
| G2 local GGUF model + licence | ❌ still open |
| G3 sherpa-onnx on Windows | ◐ prebuilt asset exists; speech build never run on Windows |
| G4 / G5 Gemini limits, LLM benchmark | ◐ harness ready, no live numbers |
| Authentication, per-user ownership | later (ADR 0006, Phase 10); **do not expose the port** |
| Reverse-proxy test for SSE buffering | Phase 10 (`X-Accel-Buffering: no` is already sent) |
| Retention/cleanup of old lessons and orphaned audio files | Phase 10 |

## 7. Honest list of what is NOT verified

1. No live Gemini or Groq call has been made by me (sandbox, no keys).
2. Voice quality has not been heard by me; only that WAVs are valid (header, mono 24 kHz, non-silent).
3. No browser `EventSource` or `<audio>` has used the API yet (Phase 4 will).
4. Windows: built and tested by CI only; the Windows branch of exclusive port binding is compiled there but never run by me.
5. Time to first audio with a real LLM and your CPU is unmeasured (target ≤ 8 s).
6. Hindi speech does not exist yet (Phase 6); Hindi lessons are text-only.

## 8. Your checklist (about 25 minutes)

1. `cd backend; cmake --build --preset dev; ctest --preset dev` → expect 262 tests passing.
2. Put `GEMINI_API_KEY` in `backend\.env`, run `.\build\dev\podclass_server.exe`, then `POST` a lesson and watch `curl.exe -N …/events` (commands in [phase-3-task-4](learning/phase-3-task-4.md) §8). Send me any error and the time until the first `segment.ready`.
3. With the speech build (Phase 2 Task 5 §8), open an `audio_url` in a browser and **listen**.
4. Stop and start the server: the lesson should still be there.

## 9. Risks carried into Phase 4

- The first audio waits for the whole lesson text from the LLM; if too slow, Phase 4/7 may need a streaming (segment-at-a-time) LLM call.
- No authentication: the web app must stay on loopback/dev until Phase 10.
- Each open stream holds a worker thread (cap 8 of 16): a real deployment needs an event-loop or more workers (ADR 0005).

## 10. Tag

`v0.3.0` after you confirm §8 (and `v0.2.0` is still waiting on the Phase 2 checklist).
