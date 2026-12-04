# Phase 1, Task 2 — Backend Skeleton: CMake + vcpkg + GoogleTest + `Result<T>`

Study notes in the 13-step teaching format.

---

## 1. The concept — "A walking skeleton"

A **walking skeleton** is the smallest version of the system that builds, runs and is tested end to end, with no real features yet. It proves the *plumbing* works: compiler flags, dependency manager, build presets, test runner and CI. Then every later feature is added to something that already builds and has tests.

We also add the first piece of real design: **`Result<T>`**, the way every backend function reports failure.

## 2. The architecture

```mermaid
flowchart TB
    subgraph Build["CMakeLists.txt"]
        W["podclass_warnings<br/>(INTERFACE: /W4 /WX or -Wall -Werror)"]
        CORE["podclass_core<br/>(STATIC library)<br/>domain/error · config/build_info"]
        SRV["podclass_server<br/>(executable, main.cpp)"]
        TST["podclass_unit_tests<br/>(GoogleTest)"]
    end
    VJ["vcpkg.json<br/>gtest @ pinned baseline"] -- "toolchain file installs" --> GT["GTest::gtest_main"]
    W -.-> CORE & SRV & TST
    CORE --> SRV
    CORE --> TST
    GT --> TST
    TST -- "gtest_discover_tests" --> CT["ctest --preset dev<br/>14 tests"]
```

**Why a library plus a thin `main`?** Tests can't link a second `main()`. Putting all logic in `podclass_core` lets both the server and the tests use the same code.

## 3. The workflow

```text
cmake --preset dev          # configure: vcpkg installs gtest, CMake writes build.ninja
cmake --build --preset dev  # Ninja compiles + links
ctest --preset dev          # runs every TEST() as its own test case
.\build\dev\podclass_server.exe
```

On every push, GitHub Actions repeats the same four commands on **Windows + MSVC** and **Linux + GCC**.

## 4. The technology

| Piece | What it does | Interview one-liner |
| :--- | :--- | :--- |
| `CMakeLists.txt` | Describes targets and their dependencies | "Modern CMake": everything is a *target* with `target_*` properties, no global flags |
| `CMakePresets.json` | Named configurations, shared by everyone | One command replaces a long list of `-D` flags; VS Code reads it too |
| `vcpkg.json` + `builtin-baseline` | Declares dependencies; pins the registry commit | The same baseline means the same library versions on every machine |
| GoogleTest | Unit-test framework | `TEST(Suite, Name)`, `EXPECT_*` continues, `ASSERT_*` stops the test |
| `gtest_discover_tests` | Registers each test with CTest | Each test passes or fails individually in CI |
| `configure_file` | Generates a header from a template | Version number has one source of truth: `project(VERSION 0.1.0)` |
| `.clang-format` | Automatic code style | No style arguments in code review |
| GitHub Actions | CI | Proves it builds on a clean Windows machine, not just mine |

## 5. Folder and files

```text
.clang-format
.github/workflows/backend.yml
backend/
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json
├── src/
│   ├── main.cpp
│   ├── config/build_info.hpp | build_info.cpp | build_info.hpp.in
│   └── domain/error.hpp | error.cpp | result.hpp
└── tests/unit/result_test.cpp | build_info_test.cpp
```

## 6. Complete code

All files are in the repository at the paths above. The most important one is [`backend/src/domain/result.hpp`](../../backend/src/domain/result.hpp).

## 7. The important code explained

**a) Warnings only for our code**

```cmake
add_library(podclass_warnings INTERFACE)
target_compile_options(podclass_warnings INTERFACE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
target_link_libraries(podclass_core PRIVATE podclass_warnings)
```

An `INTERFACE` library carries settings, not code. Linking it applies `/WX` (warnings are errors) to *our* targets only. Third-party headers would otherwise break our build with their warnings. `/utf-8` matters because lessons contain Hindi (Devanagari) text.

**b) `Result<T>` — errors as values**

```cpp
Result<int> parse_level(std::string_view text) {
    if (text == "beginner") return 1;                              // success
    return Error{ErrorCode::InvalidArgument, "unknown level"};     // failure
}
```

Inside it's a `std::variant<T, Error>`. The constructors are deliberately implicit, so `return 1;` and `return Error{...};` both work. The class is `[[nodiscard]]`, so ignoring a returned `Result` is a compiler warning, and therefore an error under `/WX`.

**Why not exceptions?** Provider failures, rate limits and cancellations are *expected* events in PodClass. They are part of normal flow and must reach the API as a clean HTTP status. A `Result` makes failure visible in the function signature. Exceptions are kept for real bugs (`BadResultAccess`).

**Why not `std::expected`?** It's C++23, and we target C++20 on three compilers. Our API mirrors it (`has_value`, `value`, `error`, `value_or`, `and_then`, `map`), so switching later is easy.

**c) Chaining with `and_then`**

```cpp
parse_level("advanced").and_then(max_segments)   // stops at the first error
```

This is how Phase 2 will chain *read input → call LLM → validate JSON → build lesson* without nested `if`s.

**d) Each `ErrorCode` maps to an HTTP status.** `NotFound` → 404, `RateLimited` → 429, `ProviderUnavailable` → 502/503. `Cancelled` is special: an interrupt is not a failure, and Phase 5 relies on that.

**e) One source of truth for the version**

```cmake
project(podclass_backend VERSION 0.1.0 ...)
configure_file(src/config/build_info.hpp.in .../build_info.hpp @ONLY)
```

`@PROJECT_VERSION@` in the template becomes `0.1.0`. The generated header lives in the build folder, never in Git.

## 8. Run it (Windows, Developer PowerShell for VS)

```powershell
cd C:\dev\PodClass\backend
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
.\build\dev\podclass_server.exe
```

The first configure takes a few minutes while vcpkg builds GoogleTest. Later runs use vcpkg's binary cache and take seconds.

## 9. Expected output

```text
100% tests passed, 0 tests failed out of 14
```

```text
PodClass 0.1.0 (MSVC 19.xx.xxxxx, C++20)
Backend skeleton OK. HTTP server arrives in Phase 3.
```

**What was actually run here:**
- GCC 13.3 and Clang 18.1 with warnings as errors: 14/14 tests pass.
- GCC with AddressSanitizer and UndefinedBehaviorSanitizer: 14/14 pass, no reports.
- `clang-format --dry-run --Werror`: clean.

This sandbox blocks vcpkg's source downloads (GitHub archive URLs return 403), so these runs used Ubuntu's GoogleTest 1.14. The MSVC + vcpkg path is proven by the **Windows CI job** (run 47334065525, commit `0457422`): MSVC 19.52 (Visual Studio 2026) with vcpkg `gtest` 1.18.0 gave `100% tests passed out of 14` and `PodClass 0.1.0 (MSVC 19.52.37029.0, C++20)`. Linux GCC CI is also green.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| `CMAKE_MAKE_PROGRAM is not set` / Ninja not found | Install Ninja, or use Developer PowerShell (it has VS's Ninja) |
| `CMAKE_CXX_COMPILER not set` on Windows | You're in normal PowerShell; open **Developer PowerShell for VS** |
| `Could not find a package configuration file provided by "GTest"` | `VCPKG_ROOT` is unset or wrong, so the toolchain file wasn't used. Check `$env:VCPKG_ROOT`, then delete `build\dev` and reconfigure |
| `error: no version database entry` / baseline errors | Your vcpkg clone is older than the baseline: `git -C $env:VCPKG_ROOT pull` |
| `warning C4xxx` stops the build | That's `/WX` working. Fix the warning; don't remove `/WX` |
| Changes to `CMakePresets.json` ignored | Delete `build\dev` (the cache remembers old values) |

## 11. Test the feature

| Test (in `result_test.cpp`) | Proves |
| :--- | :--- |
| `HoldsValueOnSuccess` / `HoldsErrorOnFailure` | Basic success and failure states |
| `ValueOnFailureThrowsBadResultAccess` | Misuse is loud, not undefined behaviour |
| `ValueOrReturnsFallbackOnlyOnFailure` | Defaults |
| `MapTransformsValueAndPassesErrorThrough` | Errors propagate through transformations |
| `AndThenChainsStepsAndStopsAtFirstError` | Pipelines stop at the first failure |
| `WorksWithMoveOnlyTypes` | Works with `std::unique_ptr` (move semantics) |
| `ResultVoid.*` | Operations with no return value |
| `ErrorCode.HasStableSnakeCaseNames` | Stable names for logs and the API |
| `BuildInfo.CompiledAsCxx20OrNewer` | The compiler really is in C++20 mode (`/Zc:__cplusplus`) |

## 12. How it connects to the next module

Task 3 covers the **C++ fundamentals** the backend depends on: RAII, smart pointers, `std::string_view`, move semantics, and `std::jthread` / `std::stop_token` for cancellation. Each comes with small tested examples in this same project. Phase 2 then adds `cpp-httplib`, `nlohmann-json`, `json-schema-validator` and `spdlog` to `vcpkg.json` and returns `Result<Lesson>` from the first LLM call.

## 13. GitHub workflow

```powershell
git pull
cd backend; cmake --preset dev; cmake --build --preset dev; ctest --preset dev
```

My commit: `feat(phase-1): backend CMake + vcpkg skeleton with Result<T> and GoogleTest`, pushed to `main`. Check the **Actions** tab on GitHub for the green `backend` workflow.

---

### Interview questions

1. *Why separate a core library from `main`?* → Testability: tests link the library without a second `main()`.
2. *What does `builtin-baseline` do?* → It pins the vcpkg registry commit, so every build resolves the same library versions.
3. *Errors: exceptions or return values?* → Return values (`Result<T>`) for expected failures; exceptions for bugs. Failures are visible in signatures, with no hidden control flow.
4. *What is `[[nodiscard]]` for?* → It makes the compiler warn when a caller ignores a `Result`, so errors can't be silently dropped.
5. *Why an `INTERFACE` target for warnings?* → It scopes the flags to our code; third-party code doesn't break our `/WX` build.
6. *How do you know it works on Windows if you developed elsewhere?* → CI on a Windows MSVC runner on every push.
