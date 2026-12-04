# Phase 1 Review and Sign-off

- **Phase:** 1 — Windows 11 Development Environment & C++ Fundamentals
- **Review date:** 4 December 2026
- **Result:** ✅ **Complete, with one note:** the setup guide still needs a run on the developer's own Windows 11 PC. Phase 2 may start.

Phase 1 turned the Phase 0 design into a working, tested C++20 project that builds the same way on a developer PC and in CI.

---

## 1. What Phase 1 Produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | [docs/setup/windows-11.md](setup/windows-11.md), [scripts/verify-env.ps1](../scripts/verify-env.ps1) | [phase-1-task-1](learning/phase-1-task-1.md) |
| 2 | `backend/` skeleton: CMake presets, vcpkg manifest (pinned baseline), `Result<T>`, GoogleTest, `.clang-format`, CI | [phase-1-task-2](learning/phase-1-task-2.md) |
| 3 | `ScopeExit` (RAII), `text::split_sentences` (`string_view`, Hindi danda), `CancellableJob` (`jthread` + `stop_token`) | [phase-1-task-3](learning/phase-1-task-3.md) |
| 4 | This review; `verify-env.ps1` run in Windows CI | [phase-1-task-4](learning/phase-1-task-4.md) |

## 2. The Backend Today

```mermaid
flowchart TB
    subgraph core["podclass_core (static library)"]
        R["domain/<br/>Result&lt;T&gt; · Error · ErrorCode"]
        U["util/<br/>ScopeExit · text::trim / split_sentences / count_words"]
        J["jobs/<br/>CancellableJob · interruptible_sleep"]
        B["config/<br/>build_info (generated version header)"]
    end
    SRV["podclass_server<br/>prints build info"] --> core
    T["podclass_unit_tests<br/>37 GoogleTests"] --> core
    CI["GitHub Actions<br/>Windows MSVC 19.52 · Linux GCC 15.2"] --> T
```

## 3. Acceptance Criteria (PROJECT_PLAN.md, Phase 1)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| `verify-env.ps1` exits 0 on a clean Windows 11 machine after following the guide | ✅ with note | Exits 0 on GitHub's Windows runner (Windows PowerShell 5.1.26100, NT 10.0.26100, the same build as Windows 11 24H2), CI run 47389205291: 9 × OK, 1 × WARN (VS Code is optional). The runner has tools preinstalled; a run on the developer's own Windows 11 PC after following the guide is still to come. |
| `cmake --preset dev` + build + `ctest` pass | ✅ | CI run 47340504604: Windows MSVC 19.52 37/37, Linux GCC 15.2 37/37 |
| C++20 with warnings as errors (`/W4 /WX` on MSVC) | ✅ | `CMakeLists.txt` `podclass_warnings`; `BuildInfo.CompiledAsCxx20OrNewer` passes on MSVC (`/Zc:__cplusplus`) |

## 4. Quality Checks

| Check | Result |
| :--- | :--- |
| Unit tests | 37 / 37 on MSVC, GCC 13 and 15, Clang 18 |
| ThreadSanitizer (threaded tests ×50) | 0 reports |
| AddressSanitizer + UndefinedBehaviorSanitizer | 0 reports |
| clang-format | Clean |
| Warnings | 0 (they are errors on every compiler) |
| Secrets in repository | None |

## 5. Findings During Phase 1

| Finding | Action |
| :--- | :--- |
| vcpkg port is `json-schema-validator`, not `nlohmann-json-schema-validator` | TECH_STACK.md corrected |
| The VS developer shell sets `VCPKG_ROOT` to Visual Studio's bundled vcpkg | Harmless (versions come from the baseline); documented in the guide; CI points it back at the pinned clone |
| Visual Studio Build Tools licence follows VS Community terms (free for individuals and open source) | Setup guide licence note |
| Windows PowerShell 5.1 aborts on native-tool stderr under `$ErrorActionPreference = 'Stop'` | Script uses `'Continue'` |
| `std::jthread::get_stop_source()` isn't `const` | Use `get_stop_token()` in `const` members |
| The sandbox can't download vcpkg sources (HTTP 403) | MSVC + vcpkg verified in CI instead |

## 6. Gates

| # | Gate | Status |
| :--- | :--- | :--- |
| G1 | vcpkg baseline, port names, licence terms | **Mostly cleared.** Baseline `ce8bee37` pinned; port names and versions recorded. Still open, as a low-risk reading task before the first release: the VS Community licence text, and SQLite (public domain), CMake (BSD-3) and Node.js (MIT) terms from source. |
| G2–G5 | GGUF model licence, sherpa-onnx spike, Gemini limits, LLM benchmark | Phase 2 |
| G6 | Audio format | Phase 3 |
| G7 | Piper Hindi voice licence | Phase 6 |
| G8 | STT / OCR benchmarks | Phase 7 |

## 7. Ready for Phase 2

Phase 2 (console prototype: notes in → structured lesson → audio file out) starts from:
- `Result<T>` for provider failures
- `CancellableJob` + `stop_token` for cancellable provider calls
- `split_sentences` for TTS chunking
- CI that will catch MSVC-only breakage on every push

New dependencies arriving in Phase 2: `cpp-httplib[openssl]`, `nlohmann-json`, `json-schema-validator`, `spdlog`.

**Sign-off:** Phase 1 complete — 4 December 2026. Outstanding: the developer's own `verify-env.ps1` run, to be pasted into PROJECT_STATUS.md.
