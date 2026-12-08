# Phase 5, Task 2 — TutorService: persisted session, answer job, answer prompt

## 1. Concept
Task 1 gave us the rules (pure state machine). Task 2 gives them a body:
- the **session is saved** after every move, so a refresh or restart restores the same state;
- a question starts an **answer job** in the background (LLM → validate → voice → store);
- an **interrupt cancels** a running answer, and a late result is thrown away.

## 2. Architecture
```mermaid
flowchart LR
    C["caller (HTTP, Task 3)"] --> TS["TutorService"]
    TS --> SM["apply_event (pure)"]
    TS --> TR[("tutor_sessions / tutor_turns<br/>SQLite")]
    TS --> LR[("lessons / segments")]
    TS --> JP["JobPool"] --> RA["run_answer"]
    RA --> AP["answer_prompt<br/>context + validation"] --> LLM["ILLMProvider"]
    RA --> TTS["ITTSEngine (optional)"] --> AS[("AudioStore")]
    RA -->|"AnswerReady / AnswerFailed"| TS
```

## 3. Workflow
```
request ─► lock ─► load session ─► sync with lesson ─► apply_event ─► save ─► effects
   effects: StartAnswerJob → turn row (pending) → JobPool;  CancelAnswerJob → cancel + turn cancelled;  ResumeAt → returned
worker:  prompt → LLM → parse/validate → voice (optional) → lock → AnswerReady accepted? → save + turn ready
                                                                   └ no (stale) → turn cancelled, nothing played
```

## 4. Technology
Existing pieces only: `JobPool` (stop tokens), SQLiteCpp (migration v2), `ILLMProvider`, `ITTSEngine`, `AudioStore`, nlohmann_json.

## 5. Files
```
src/storage/tutor_repository.hpp           interface: sessions + turns
src/storage/sqlite_lesson_repository.*     migration v2 + implementation (same connection and lock)
src/services/answer_prompt.hpp/.cpp        context, injection defence, answer validation
src/services/tutor_service.hpp/.cpp        the service
src/services/lesson_prompt.*               neutralise_tag() made public and reused
tests/unit/answer_prompt_test.cpp (10)  tutor_repository_test.cpp (11)  tutor_service_test.cpp (19)
```

## 6. Complete code
In the repository. Read in this order: `tutor_repository.hpp`, `answer_prompt.hpp`, `TutorService::load_synced`, `dispatch`, `run_answer`.

## 7. Important code explained
- **Sync instead of callbacks.** `load_synced` looks at the lesson (how many segments exist, is it finished or failed) and feeds the machine `SegmentReady`/`GenerationFinished`/`GenerationFailed`. The lesson worker needs no tutor hook, and a restart loses nothing.
- **One mutex** around load → apply → save keeps the saved session consistent. The slow work (LLM, voice) runs outside it; only the final "accept the answer" step takes it.
- **Stale answers.** When the worker finishes, it asks the machine: `AnswerReady(job)`. If the student interrupted meanwhile (state is no longer `Answering` with that job id) the answer is discarded and the turn is marked cancelled. This is what the "interrupt twice quickly" rule needs.
- **Job key includes the job id** (`answer:<lesson>:<n>`): the pool allows one job per key, and a cancelled answer may still be winding down when the next question arrives.
- **Queue full → `RateLimited`,** the turn is marked failed and the session goes back to `Interrupted`: the question is never silently lost and the student can try again.
- **Prompt-injection defence** (same layers as lessons): our rules only in the system instruction; the lesson text, history and question only in user content inside tags; every tag we use is neutralised inside untrusted text (`</student_question>` typed by the student becomes `[/student_question>`); the model has no tools; the output is a schema-validated JSON whose `spoken_text` may not contain `$`, `\`, `^{`, `` ``` ``, `**`.
- **Context stays small:** the interrupted segment in full (≤ 3000 characters), its neighbours shortened (≤ 1000), the rest omitted; after the lesson a short digest of every segment; the last 3 finished Q&A pairs. Cutting never splits a Hindi character.
- **Voice problems degrade to a text-only answer** (a written answer is still worth showing); a cancelled voice call cancels the turn.
- **Crash recovery:** `recover()` turns a session left in `Answering` into `Interrupted` (its stored place is kept) and its pending turn into `failed`.
- **A bug the sanitizer found (in my test, not the product):** `for (auto& t : *db->turns(id))` iterates a vector owned by a destroyed temporary. ASan reported *stack-use-after-scope*. Keep the `Result` in a variable first.

## 8. Run
```powershell
cd backend
cmake --build --preset dev
ctest --preset dev -R "Tutor|AnswerPrompt" --output-on-failure
```

## 9. Expected output
`40 tests` for these three groups pass in well under a second; whole suite **336 tests**. Also run: ASan/UBSan (all), 100 repeats of the service tests (0 failures), ThreadSanitizer 3×5 runs (0 reports).

## 10. Common problems
| Symptom | Cause |
| :--- | :--- |
| `Conflict: cannot ask a question while playing` | interrupt first |
| `InvalidArgument: not the segment being played` | the client reported another segment than the server believes is playing |
| `RateLimited` on ask | answer queue (8) full; session stays interrupted, retry |
| Turn `failed: the tutor's answer was not usable` | the model's JSON failed validation (e.g. LaTeX in `spoken_text`); a single repair attempt is **not** implemented yet |
| ambiguous `testing::` in a test | `using namespace podclass` + gtest: write `podclass::testing::` |

## 11. Test
Persistence round-trips and rejects inconsistent sessions; each turn finishes exactly once; deleting a lesson deletes its tutor data; SQL in a question is stored as data; prompt contains focus/neighbours/history and omits far segments; hostile tags cannot close a block; answer validation; service: follows a lesson being made, failed lesson, exact resume place, survives a restart, answer voiced and stored, text-only fallback, provider error, unusable answer, hostile question, history, question after the lesson, **interrupt cancels answer 1 and only answer 2 plays**, a late answer that ignores the cancel is discarded, queue full, crash recovery.

## 12. Connection to next module
**Task 3** puts HTTP in front: `POST /lessons/{id}/interrupt`, `/questions`, `/resume`, `GET /lessons/{id}/tutor`, audio for answers, and the delivery of `answer.ready`. The lesson SSE stream closes at the lesson's terminal event, so answers need their own delivery (Task 3 decides: a tutor event stream or polling). Quick actions are the `AnswerStyle` already supported here.

## 13. GitHub workflow
Commit `feat(phase-5): TutorService with persisted sessions, answer jobs and answer prompt`; push to `main`; check the backend workflow (Windows MSVC `/W4 /WX` and Linux GCC).

## Interview questions
1. *How do you make a stale answer harmless?* → Job ids and the state machine: only the active job's result is accepted; the rest is discarded.
2. *Why does the tutor read the lesson's progress instead of being called by the lesson worker?* → Fewer moving parts; restart-proof; the saved session is the single truth.
3. *How do you protect the tutor prompt from a malicious question or lesson text?* → Data blocks, neutralised tags, no tools, schema-validated output, plain-words check.
