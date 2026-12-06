# Phase 3, Task 3 — The Job Scheduler and the Lesson Endpoints

Study notes in the 13-step teaching format.

---

## 1. The concept — "Accept now, work later"

Making a lesson takes seconds to minutes (LLM call, then voicing each segment). An HTTP request that blocks that long would time out, tie up a server thread, and give the student a frozen screen. So the server uses the **asynchronous request** pattern:

1. `POST /api/v1/lessons` checks the input, writes a row with status `generating`, queues a job, and answers **202 Accepted** with the lesson's id **immediately**.
2. A **worker thread** does the slow work and writes progress to the database.
3. The client **polls** `GET /api/v1/lessons/{id}` (Task 4 adds a live stream) and sees segments appear one by one.

The queue is **bounded** on purpose. The free LLM quota is shared; unlimited queued work would just make everyone fail slowly. When the queue is full the server says "busy" (429 + `Retry-After`) at once.

## 2. The architecture

```mermaid
flowchart LR
    C["Client"] -- "POST /lessons" --> R["lesson_routes"]
    R --> S["LessonService.start()"]
    S -- "validate" --> V["ExplanationEngine::validate_request"]
    S -- "create 'generating'" --> DB[("SQLite")]
    S -- "submit(id, job)" --> P["JobPool<br/>N workers, bounded queue"]
    R -- "202 + id + Location" --> C
    P --> W["worker: LessonService::run"]
    W --> L["ExplanationEngine → LLM chain"]
    W --> T["ITTSEngine (Kokoro)"]
    W --> A["AudioStore (sha-256 name)"]
    W -- "add_segment ... finish" --> DB
    C -- "GET /lessons/{id}" --> DB
```

## 3. The workflow — one lesson

1. **Validate:** empty / over 20,000 characters / unknown language or level → **400**, nothing stored, no LLM call.
2. **Create row** `generating`; `JobPool::submit(id, job)`. Queue full → remove the row again, answer **429**.
3. **Worker:** if cancelled while waiting → `cancelled`. Else call the LLM chain (validated, one repair).
4. Save the title. For each segment: voice it (`spoken_text` only) → WAV → `AudioStore::put` → `add_segment` (with the hash and duration). The stop token is checked before every segment.
5. `finish(completed)`. Any error → `finish(failed, error)`, a stop → `finish(cancelled)`.
6. **No voice for this language** (e.g. Hindi before Phase 6): the lesson still completes, as **text only**.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| **202 Accepted + `Location`** | "Received, not done" | The REST way to start long work; the header says where to look |
| **Thread pool** (`std::thread` workers, `std::condition_variable`) | Bounded parallelism | Threads are reused; at most N jobs at once |
| **Bounded queue** | Backpressure | Refuse early (429) instead of failing late |
| **`std::stop_source` / `stop_token`** | Cancellation | One source per job, kept in a map by id, so `cancel(id)` finds it |
| **Dependency injection** (`shared_ptr` interfaces) | Testability | The service takes `ILLMProvider`, `ITTSEngine`, `ILessonRepository`: tests pass fakes |
| **Composition root** (`app/provider_factory`, `main.cpp`) | One place that builds real objects | The CLI and the server build the same provider chain |
| **Member order** | Safe destruction | `JobPool pool_` is declared **last**, so it is destroyed (and its threads joined) **first**, before the objects the jobs use |

## 5. Folder and files

```text
backend/src/jobs/job_pool.{hpp,cpp}
backend/src/services/lesson_service.{hpp,cpp}
backend/src/services/explanation_engine.*        # + validate_request()
backend/src/api/lesson_routes.{hpp,cpp}          # POST/GET lessons, lesson_to_json
backend/src/app/provider_factory.{hpp,cpp}       # settings -> chain + voice (shared)
backend/src/main.cpp                              # podclass_server composition root
backend/src/transport/https_client.cpp           # loopback bypasses the proxy
backend/tests/unit/{job_pool,lesson_service,lesson_routes}_test.cpp
backend/tests/fakes/sample_lesson.hpp
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) The pool's contract**

```cpp
Result<void> submit(const std::string& key, Work work);   // RateLimited: full · Conflict: duplicate · Cancelled: closing
bool cancel(const std::string& key);                      // queued or running
```

A map `key -> stop_source` covers jobs both waiting and running. A job cancelled while queued still runs once, sees its token already stopped, and records `cancelled`, so the database never keeps a lesson "generating" forever.

**b) Shutdown drains, it doesn't drop**

```cpp
for (auto& [key, stop] : live_) stop.request_stop();   // everything is told to stop
// workers still pop each queued job, which immediately sees the stop and finishes "cancelled"
```

**c) Undo on refusal**

```cpp
auto submitted = pool_.submit(id, ...);
if (!submitted) { (void)repository_->remove(id); return submitted.error(); }
```

A refused request must not leave a ghost "generating" row.

**d) Graceful degradation**

```cpp
if (!clip && clip.error().code == ErrorCode::InvalidArgument) voice_usable = false;  // text-only from here
```

Only "no voice for this language" degrades. A real voice crash (`ProviderUnavailable`) fails the lesson, so problems are not hidden.

**e) Malformed ids never reach SQL.** `GET /lessons/{id}` first checks `is_lesson_id` (exactly `lsn_` + 16 hex). `x' OR 1=1` and `..%2f..%2fetc` get a plain 404. Defence in depth: the repository also uses bound parameters.

**f) A real bug found by a real run: the proxy and localhost.** The sandbox end-to-end run reported `local HTTP 405`. Cause: `HttpsClient` sent *every* request through `HTTPS_PROXY`, including `http://127.0.0.1:18999` (the local LLM). A proxy cannot reach your own machine, and would see local traffic. Fix: loopback hosts bypass the proxy (the standard `NO_PROXY` behaviour). Test: `LoopbackBypassesTheConfiguredProxy`. Unit tests with fakes could never have found this; only a run with the real HTTP stack did.

**g) What the response looks like**

```json
{"id":"lsn_…","status":"completed","title":"Ohm's law","error":null,
 "segments":[{"index":1,"kind":"equation_walkthrough","display_text":"$$V = I R$$",
              "spoken_text":"Voltage equals current times resistance.",
              "audio_url":"/api/v1/audio/<64 hex>.wav","duration_ms":2605}]}
```

`display_text` is for the screen (LaTeX allowed); `spoken_text` is what was voiced.

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev                                   # 218 tests, no keys needed

# Real server (needs GEMINI_API_KEY in backend\.env; add the speech settings from Phase 2 Task 5 for audio)
.\build\dev\podclass_server.exe --port 8080
```

In another window:

```powershell
curl.exe -i -X POST http://127.0.0.1:8080/api/v1/lessons -H "Content-Type: application/json" `
  -d '{\"notes\":\"Ohm law: V = IR\",\"language\":\"en\",\"level\":\"school\"}'
curl.exe http://127.0.0.1:8080/api/v1/lessons/lsn_xxxxxxxxxxxxxxxx        # repeat until "completed"
curl.exe "http://127.0.0.1:8080/api/v1/lessons?limit=5"
```

(PowerShell quoting is awkward for JSON; saving the body in `body.json` and using `-d "@body.json"` is easier.)

## 9. Expected output

```text
HTTP/1.1 202 Accepted
Location: /api/v1/lessons/lsn_0145f7a56798accc
{"id":"lsn_0145f7a56798accc","links":{"self":"/api/v1/lessons/lsn_0145f7a56798accc"},"status":"generating"}
```

Polling shows `generating 0 → 1 → 2 segments → completed 3`.

**What was actually run (Linux sandbox):**
- 218/218 tests (199 unit + 19 integration); ASan/UBSan clean; ThreadSanitizer clean on 3 consecutive runs (the pool and service are concurrent code).
- **A real end-to-end run over HTTP:** `podclass_server` + a tiny fake OpenAI-style LLM on localhost + the **real Kokoro voice**. Result: 202, then progressive segments, then `completed` with three real mono 24 kHz WAV files (3.13 s, 2.61 s, 2.36 s) in `data/audio/xx/<hash>.wav`; the list endpoint showed the lesson; bad input gave the 400 envelope; Ctrl+C stopped the server.
- **Not run:** a real Gemini or Groq call, and anything on Windows (CI builds and tests Windows).

## 10. Common problems

| Message | Fix |
| :--- | :--- |
| `no LLM provider is configured` (server exits 2) | Put `GEMINI_API_KEY` in `backend\.env` or set it in the shell |
| Lesson stays `generating` for a long time | The LLM is slow or rate-limited; check `error` after it turns `failed`; try again later |
| `status: failed`, `provider_unavailable` ... `local HTTP 405` | Old build without the loopback-proxy fix, or the local server path is wrong |
| `429 rate_limited` on POST | Queue full (16 waiting) or your IP is over the request limit; wait for `Retry-After` |
| Segments have `audio_url: null` | No voice configured (`PODCLASS_TTS_MODEL_DIR`) or no voice for that language: text-only by design |
| `Marked N unfinished lesson(s) ... as failed` at start | Normal after a crash or Ctrl+C mid-lesson: the recovery step ran |
| First start takes seconds | Loading the Kokoro model |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `JobPool.NeverRunsMoreThanTheWorkerCount` | Real concurrency limit |
| `JobPool.FullQueueIsRefusedAsBusy`, `DuplicateKeys...` | Backpressure, uniqueness |
| `JobPool.CancelWhileQueuedGivesTheJobAStoppedToken` | Cancel before start |
| `JobPool.ShutdownLetsQueuedJobsSeeStop...`, `ThrowingJob...` | Clean shutdown; a bad job can't kill a worker |
| `LessonService.CompletesALessonWithVoicedSegments` | Whole pipeline; LaTeX never voiced |
| `...UnsupportedVoiceLanguageKeepsTheLessonAsText`, `WithoutAVoice...` | Graceful degradation |
| `...BadInputIsRefused...`, `FullQueueIsBusyAndLeavesNoRowBehind` | No ghost rows, no wasted LLM calls |
| `...CancelWhileGenerating...`, `ShutdownCancelsInFlightLessons`, `RecoverFails...` | Cancel and crash recovery |
| `LessonRoutes.*` (6) | 202 + `Location`, 400 envelope, failed-lesson error, 404 for hostile ids, paging, 405/415 |
| `HttpsClient.LoopbackBypassesTheConfiguredProxy` | The bug above stays fixed |

## 12. How it connects to the next module

**Task 4:** polling wastes requests and feels laggy. We add **Server-Sent Events**: `GET /api/v1/lessons/{id}/events` keeps one HTTP response open and pushes `segment.ready`, `lesson.completed`, `lesson.failed` as they happen. An in-memory **event hub** (the service publishes, SSE subscribers wait) plus `POST /api/v1/lessons/{id}/cancel`. Each open stream holds a worker thread (ADR 0005), so the stream count is capped.

## 13. GitHub workflow

Commit: `feat(phase-3): JobPool, LessonService and POST/GET /api/v1/lessons`, pushed to `main`.

---

### Interview questions

1. *Why return 202 instead of waiting?* → The work takes longer than a request should block; 202 + a status URL lets the client poll or subscribe, and the server stays responsive.
2. *Why a bounded queue?* → Backpressure: reject early and visibly rather than accept unlimited work that all times out; protects the shared free LLM quota.
3. *How does cancellation reach a job that hasn't started?* → Its `stop_source` is registered at submit time; cancel flips it, and the job sees a stopped token as its first action.
4. *Why declare the pool as the last member?* → Members are destroyed in reverse order, so the pool (and its threads) goes first, before the repository and engine the running jobs still use.
5. *How do you stop a crash from leaving "generating" lessons forever?* → On start, mark every lesson still generating as failed.
6. *What did running the real stack teach that unit tests could not?* → The proxy setting was applied to localhost; fakes never exercise the real transport's proxy logic.
