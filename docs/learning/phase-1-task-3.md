# Phase 1, Task 3 — C++ Fundamentals for the PodClass Backend

Study notes in the 13-step teaching format. Each idea is taught through **real backend code** that later phases use, with tests that prove it works.

| Concept | Where it lives | Used later in |
| :--- | :--- | :--- |
| RAII | `util/scope_exit.hpp` | Deleting temp audio and photos (Phase 7), DB transactions (Phase 9) |
| `std::string_view` | `util/text.{hpp,cpp}` | Splitting `spoken_text` into sentences for TTS (Phases 2, 6) |
| Smart pointers | `jobs/cancellable_job.*` (`shared_ptr<State>`) | Provider objects (`unique_ptr<ILLMProvider>`), shared job state |
| Move semantics | `CancellableJob` is move-only | Passing lessons, audio buffers and jobs without copies |
| `std::jthread` / `std::stop_token` | `jobs/cancellable_job.*` | Interrupt → cancel generation (Phase 5) |
| Errors as values | `domain/result.hpp` (Task 2) | Every service and provider call |

---

## 1. The concept

Modern C++ is safe when **ownership is explicit**. Every resource (memory, file, thread, lock, socket) has exactly one clear owner, and is released automatically when that owner goes away. Four ideas make this work:

1. **RAII:** the destructor releases the resource.
2. **Smart pointers:** they say who owns heap memory.
3. **Move semantics:** ownership can be *transferred* cheaply instead of copied.
4. **Views** (`std::string_view`): read data you *don't* own, without copying it.

C++20 adds **`std::jthread` and `std::stop_token`**: threads that clean up after themselves and can be asked to stop.

## 2. The architecture

```mermaid
flowchart LR
    subgraph Owner["CancellableJob (owner, move-only)"]
        SP1["shared_ptr&lt;State&gt;"]
        JT["std::jthread<br/>(declared last → destroyed first)"]
    end
    subgraph Worker["worker thread"]
        SP2["shared_ptr&lt;State&gt; copy"]
        TOK["std::stop_token"]
    end
    ST["State (heap)<br/>mutex · condition_variable · done · error"]
    SP1 --> ST
    SP2 --> ST
    JT -- "runs" --> Worker
    JT -- "request_stop()" --> TOK
```

`State` lives as long as *either* side still needs it (reference count). The `jthread` member is destroyed first, which **requests stop and joins**, so the object never disappears while its thread is running.

## 3. The workflow — an interrupt, in miniature

1. The server starts a `CancellableJob` that generates segments in a loop, checking `token.stop_requested()` between steps.
2. The student presses **Interrupt** → `job.request_stop()`.
3. The worker sees the token at its next check, or is woken instantly from `interruptible_sleep`, and returns.
4. `done` becomes true and the condition variable notifies anyone waiting in `wait_for`.
5. When the job object is destroyed, `jthread` joins: no thread leaks.

## 4. The technology — the ideas, one at a time

### 4.1 RAII (Resource Acquisition Is Initialization)

Get the resource in a constructor, release it in the destructor. Destructors run on **every** way out of a scope: normal end, `return`, or exception. That's why C++ has no `finally`.

```cpp
{
    std::lock_guard lock(mutex);    // locks
    ...                             // may throw
}                                   // unlocks — always
```

`ScopeExit` is a general-purpose RAII guard for one-off cleanups:

```cpp
auto cleanup = ScopeExit([&] { std::filesystem::remove(tmp_photo); });
auto text = ocr(tmp_photo);   // even if this throws, the photo is deleted
```

### 4.2 Smart pointers

| Type | Ownership | Cost | Use in PodClass |
| :--- | :--- | :--- | :--- |
| `std::unique_ptr<T>` | Exactly one owner; move-only | Same as a raw pointer | Default choice: `unique_ptr<ILLMProvider>` held by the service |
| `std::shared_ptr<T>` | Shared; freed when the last owner goes | Atomic reference count | State shared between a job and its thread |
| `std::weak_ptr<T>` | Observes a `shared_ptr` without owning it | — | Breaking reference cycles, caches |
| `T*` / `T&` | **Non-owning** | — | Parameters: "I use it, I don't own it" |

Rules: never write `new`/`delete` yourself; use `std::make_unique` / `std::make_shared`. Choose `unique_ptr` unless sharing is really needed.

**Why `shared_ptr` in `CancellableJob`?** The worker thread and the owner both use `State`. With shared ownership, moving the job object, or destroying it in any order, can't leave the thread pointing at freed memory.

### 4.3 Move semantics

- An **lvalue** has a name and an address (`job`). An **rvalue** is a temporary (`make_job()`), or something you've said you're done with (`std::move(job)`).
- **`std::move` doesn't move anything.** It's a cast to an rvalue reference that says "you may take my contents". The move constructor does the actual transfer.
- After a move, the source is in a **valid but unspecified** state. Only destroy it or assign to it. (`CancellableJob` defines its moved-from state: `done()` returns true.)
- **Rule of zero:** if your members manage themselves (`shared_ptr`, `jthread`, `std::string`), `= default` the special members and the compiler does the right thing. `CancellableJob` copy is `= delete` (you can't copy a running thread), and move is `= default`.

```cpp
CancellableJob moved = std::move(original);   // ownership of the thread transfers
```

### 4.4 `std::string_view`

A `(pointer, length)` view of characters someone else owns. Passing one costs two machine words, and slicing it (`substr`) never allocates.

```cpp
std::string_view trim(std::string_view s) noexcept;   // accepts std::string, literals, slices
```

**The danger is lifetime.** A view must not outlive its string:

```cpp
std::string_view v = std::string("temp");   // BUG: the temporary dies at the semicolon
```

`split_sentences` returns views *into the caller's text*. The caller keeps the text alive while using them. The test `ReturnsAViewIntoTheOriginalNotACopy` proves no copy is made by comparing `data()` pointers.

**Unicode note:** C++ strings are bytes. Hindi's sentence end `।` (danda, U+0964) is 3 bytes in UTF-8 (`E0 A5 A4`), so it's matched as a 3-byte substring, not as a `char`. MSVC needs `/utf-8` to read source files this way, which is why it's in `CMakeLists.txt`.

### 4.5 Threads: `std::jthread` and `std::stop_token`

| | `std::thread` | `std::jthread` (C++20) |
| :--- | :--- | :--- |
| Destroyed while running | **`std::terminate()`**: the program dies | Requests stop, then **joins** |
| Cancellation | Build your own flag | Built-in `stop_source` / `stop_token` |

Cancellation is **cooperative**. Nothing kills a thread from outside; the work checks `token.stop_requested()` at safe points. That's what makes it safe: no half-written files, no locks held forever.

`std::condition_variable_any::wait_for(lock, token, timeout, pred)` is a C++20 wait that also wakes on a stop request. `interruptible_sleep` uses it so a 60-second provider retry back-off ends *instantly* when the student interrupts.

**Exceptions and threads:** an exception escaping a thread function calls `std::terminate`. The job catches it, stores it in a `std::exception_ptr`, and the owner can rethrow or log it.

**Data races:** the `done` flag is only touched under the mutex, and test counters are `std::atomic`. ThreadSanitizer confirms there are no races.

## 5. Folder and files

```text
backend/src/util/scope_exit.hpp
backend/src/util/text.hpp, text.cpp
backend/src/jobs/cancellable_job.hpp, cancellable_job.cpp
backend/tests/unit/scope_exit_test.cpp
backend/tests/unit/text_test.cpp
backend/tests/unit/cancellable_job_test.cpp
backend/CMakeLists.txt            # new sources + Threads::Threads
```

## 6. Complete code

All files are in the repository at the paths above, with comments explaining each decision.

## 7. The important code explained

**Member order decides destruction order**

```cpp
std::shared_ptr<State> state_;
std::jthread thread_;     // declared last => destroyed first => joined first
```

Members are destroyed in **reverse** declaration order. Putting the thread last means it's joined before anything it might use is released. This is a classic interview question.

**The thread owns a copy of the shared pointer**

```cpp
thread_ = std::jthread([state = state_, work = std::move(work)](std::stop_token token) { ... });
```

This is an *init-capture*: `state = state_` copies the `shared_ptr` (count becomes 2), and `work = std::move(work)` moves the function into the lambda. `std::jthread` sees the lambda takes a `std::stop_token` first and passes its own token automatically.

**Waiting without busy-looping**

```cpp
state_->cv.wait_for(lock, timeout, [this] { return state_->done; });
```

The predicate form handles spurious wake-ups. `notify_all()` is called after the lock is released.

**Sentence boundaries only before whitespace.** `3.14` and `e.g.x` are not split, while `Really?!` and `...` stay attached to their sentence.

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev
# just the new tests:
.\build\dev\podclass_unit_tests.exe --gtest_filter="CancellableJob*:InterruptibleSleep*"
```

## 9. Expected output

```text
100% tests passed, 0 tests failed out of 37
```

**What was actually run here:**
- GCC 13.3 and Clang 18.1 (`-Werror`): 37/37 pass.
- ThreadSanitizer: the job tests were repeated 50×, giving 50/50 passes and 0 race reports.
- AddressSanitizer + UBSan: 37/37, no reports.
- Windows MSVC 19.52 (GitHub Actions run 47340504604): 37/37 pass. Linux GCC 15.2 CI: 37/37 pass.

## 10. Common problems

| Symptom | Cause | Fix |
| :--- | :--- | :--- |
| Program aborts when an object holding a thread is destroyed | `std::thread` destroyed while joinable | Use `std::jthread` |
| Interrupt takes seconds to work | Work only checks the token between long blocking calls | Check more often; use `interruptible_sleep`; pass the token into provider calls (Phase 2) |
| Garbage text or crash after `split_sentences` | Views outlived the source string | Keep the source `std::string` alive; copy to `std::string` if storing |
| `ThreadSanitizer: data race` | Shared variable written without a lock or atomic | Guard with a mutex, or use `std::atomic` |
| Hindi text garbled in MSVC builds | Source not read as UTF-8 | `/utf-8` (already set) |
| Use-after-move bug | Reading an object after `std::move` | Only assign to or destroy moved-from objects |
| `error: passing 'const std::jthread' … discards qualifiers` | `get_stop_source()` isn't `const` | Use `get_stop_token()` in `const` functions (a real bug hit while writing this task) |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `ScopeExit.RunsCleanupWhenExceptionUnwindsTheStack` | RAII cleans up on exceptions |
| `ScopeExit.GuardsRunInReverseOrderOfCreation` | Destructors run last-in, first-out |
| `Trim.ReturnsAViewIntoTheOriginalNotACopy` | `string_view` doesn't copy |
| `SplitSentences.SplitsHindiOnDanda` / `HandlesHinglishMixingBothTerminators` | Multilingual sentence splitting |
| `SplitSentences.DoesNotSplitDecimalsOrInsideTokens` | Edge cases |
| `CancellableJob.RequestStopEndsALongRunningLoopEarly` | Cancellation reacts within 1 s |
| `CancellableJob.DestructorStopsAndJoinsTheThread` | No leaked threads |
| `CancellableJob.MovingTransfersOwnershipOfTheRunningThread` | Move semantics |
| `CancellableJob.ExceptionInWorkIsCapturedNotFatal` | `exception_ptr` across threads |
| `InterruptibleSleep.WakesImmediatelyOnStopRequest` | A 60 s wait ends in < 1 s on interrupt |

## 12. How it connects to the next module

This completes Phase 1's code. **Phase 2** (console prototype) adds `cpp-httplib`, `nlohmann-json`, `json-schema-validator` and `spdlog`, and builds the first `ILLMProvider` (Gemini). The provider call takes a `std::stop_token`, returns `Result<Lesson>`, uses `split_sentences` to chunk `spoken_text` for TTS, and runs inside a `CancellableJob`.

## 13. GitHub workflow

Commit: `feat(phase-1): C++ fundamentals - ScopeExit, string_view text utils, CancellableJob with jthread/stop_token`, pushed to `main`. CI runs on Windows MSVC and Linux GCC.

---

### Interview questions

1. *What is RAII?* → Tie a resource to an object's lifetime; the destructor releases it on every exit path, including exceptions.
2. *`unique_ptr` vs `shared_ptr`?* → One owner and zero overhead, vs shared ownership with an atomic reference count. Default to `unique_ptr`.
3. *What does `std::move` do?* → Nothing at runtime: it's a cast to an rvalue reference that allows a move constructor or assignment to take the contents.
4. *What's dangerous about `string_view`?* → It doesn't own data, so it can dangle if the source dies first.
5. *Why `jthread` over `thread`?* → It joins automatically (no `terminate`) and has built-in cooperative cancellation.
6. *How do you cancel a thread safely?* → Cooperatively, with a stop token checked at safe points. Never kill it from outside.
7. *In what order are members destroyed?* → Reverse declaration order, so the thread is declared last to be joined first.
8. *How did you check for race conditions?* → ThreadSanitizer, with the threaded tests repeated 50 times.
