# Phase 5, Task 1 — The Tutor State Machine (pure C++)

## 1. Concept
Module B lets the student **interrupt** the lesson, **ask**, hear an **answer** and **resume exactly where they stopped**. Many things can happen at once (a new segment arrives while the student asks; the answer arrives after they interrupted again). A **state machine** makes every allowed move explicit and every other move an error.

The key idea is a **functional core**: `apply_event(session, event) → new session + effects`. The function does nothing itself (no database, no threads, no network). It *returns* what must be done (start an answer job, cancel one, tell the client where to resume). A later service performs those effects. Result: the whole behaviour can be tested exhaustively on a laptop in milliseconds.

## 2. Architecture
```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Generating: LessonRequested
    Generating --> Playing: SegmentReady(0)
    Generating --> Failed: GenerationFailed
    Playing --> Playing: SegmentFinished (next is ready)
    Playing --> Buffering: SegmentFinished (next not ready)
    Buffering --> Playing: SegmentReady
    Playing --> Interrupted: Interrupt(k, offset)
    Buffering --> Interrupted: Interrupt
    Interrupted --> Answering: Ask
    Interrupted --> Playing: Resume
    Answering --> AnswerPlaying: AnswerReady(job)
    Answering --> Interrupted: Interrupt (cancels the job) / AnswerFailed
    AnswerPlaying --> Interrupted: Interrupt (follow-up)
    AnswerPlaying --> Playing: Resume
    Playing --> Completed: last segment finished
    Completed --> Answering: Ask
    Failed --> Generating: Retry
```
Added to ARCHITECTURE.md §6: `Answering → Interrupted` (the Phase 5 rule "interrupting twice quickly cancels the first answer").

## 3. Workflow
```
client/server/answer-job event ──► apply_event(session, event)
                                     ├─ error (Conflict / InvalidArgument): nothing changes
                                     └─ ok: { new session, [effects] }  ──► caller saves + performs effects
```

## 4. Technology
C++20 `std::variant` for events and effects (a closed list; the compiler helps), `std::visit`, the existing `Result<T>`. No new dependency.

## 5. Files
```
backend/src/domain/tutor_state.hpp / .cpp
backend/tests/unit/tutor_state_test.cpp      (33 tests)
backend/CMakeLists.txt                        (two lines)
```

## 6. Complete code
In the repository. The parts you should read: the `TutorSession` struct, the event/effect lists in the header, `on_interrupt`, `on_ask`, `on_resume`, and the invariants comment above `is_consistent`.

## 7. Important code explained
- **Resume never guesses.** `Interrupt` stores `(segment, offset)`; `Resume` returns exactly that in a `ResumeAt` effect. If the student interrupted while *buffering* nothing was playing, so the stored place is the start of the segment they were waiting for.
- **Double tap is not an error.** Interrupt while already interrupted succeeds and changes nothing (the first place wins).
- **Interrupt while answering** returns `CancelAnswerJob{id}` and clears `active_answer_job`.
- **Stale answers are ignored, not errors.** If answer job 1 finishes after the student interrupted and asked again (job 2), `AnswerReady{1}` succeeds and changes nothing. That is what prevents duplicate answers.
- **Job ids only grow** (`answer_jobs_started`), also across Retry, so an old job can never be mistaken for a new one.
- **A question after the lesson** (`Completed → Answering`) has no place to return to; `after_lesson` makes `Resume` go back to `Completed`.
- **Failure in the middle of a lesson:** the student can still finish what exists; the end then becomes `Failed` (not `Completed`), matching the `lesson.failed` event.
- **Lesson generation keeps running during an interrupt.** ARCHITECTURE §5.2 says "cancel pending generation"; I read that as the *answer* job, because cancelling the lesson would make Resume impossible. Segments that arrive while interrupted are counted.
- **`is_consistent()`** states eight invariants. Task 2 will use it to reject a corrupt saved session.
- **A C++ trap I hit:** naming the function `apply` clashed with `std::apply` through argument-dependent lookup (the argument is a `std::variant`), giving a confusing "incomplete type tuple_size" error. Renamed to `apply_event`.

## 8. Run
```powershell
cd backend
cmake --build --preset dev
ctest --preset dev -R TutorState --output-on-failure
```

## 9. Expected output
`33 tests from TutorState` pass, in about a second. Whole suite: **295 tests**.

## 10. Common problems
| Symptom | Cause |
| :--- | :--- |
| "incomplete type tuple_size<variant>" | the function was called `apply` (use `apply_event`) |
| `Conflict: cannot resume while playing` | the client sent Resume without a prior Interrupt: by design |
| Answer never plays | its job id is not the active one (a newer question replaced it) |

## 11. Test
- every edge of the diagram, one test each;
- the Phase 5 rules: stored place is exact; double interrupt cancels job 1; the late answer of job 1 is ignored; Resume returns the stored place;
- rejections: wrong-state table, bad index/offset/empty/too-long question;
- **exhaustive search:** every event in every state reachable from `Idle` (bounded at 5,000 distinct sessions): the result is an error (Conflict/InvalidArgument) or a session that passes `is_consistent`, and all nine states are reached;
- a **random walk** of 20,000 events (fixed seed) never breaks an invariant.

Run on the ASan/UBSan build here; CI also compiles it with MSVC `/W4 /WX`.

## 12. Connection to next module
**Task 2** gives the machine a body: a `TutorService` that keeps one session per lesson, saves it in SQLite after every transition (so a refresh restores the same state), and performs the effects (start/cancel an answer job on the existing `JobPool`). The answer prompt (segment k + neighbours + rolling history, uploaded text treated as data) is written there.

## 13. GitHub workflow
Commit `feat(phase-5): tutor state machine as a pure function with exhaustive tests`, push to `main`, check both CI workflows (backend: Windows MSVC and Linux GCC).

## Interview questions
1. *Why a pure function instead of a class that does the work?* → Testable without threads or a database; replayable; the side effects are explicit.
2. *How do you avoid two answers when the user interrupts twice?* → Job ids; only the active id is accepted; the old job is cancelled and its late result is ignored.
3. *How do you know the machine has no illegal states?* → Invariants plus an exhaustive search and a random walk.

> **Update (Task 4):** the client is authoritative about where the student is. `SegmentFinished` and `Interrupt` accept any segment the server already has (`0 ≤ index < segments_ready`; while buffering also `== segments_ready`) and move the cursor there. The first version insisted on the segment the server thought was playing, which broke as soon as the student seeked.
