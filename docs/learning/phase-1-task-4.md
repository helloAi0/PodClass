# Phase 1, Task 4 — Phase 1 Review (the Whole of Phase 1 in One Page)

Study notes in the 13-step teaching format. **Revise from this page before an interview.**

---

## 1. The concept — verifying the environment in CI

A setup script is only trustworthy if it has run on the platform it's for. We can't watch your PC, so GitHub's **Windows runner** runs `verify-env.ps1` under Windows PowerShell 5.1 on every relevant push. A green check means the script's Windows-only logic (vswhere, `cl.exe`, `npm.cmd`) really works.

## 2. The architecture — Phase 1 in 60 seconds

> The backend is a **CMake** project built with **Ninja** and **MSVC** in C++20, with warnings as errors. Libraries come from **vcpkg** in manifest mode, pinned by a `builtin-baseline` commit. Logic lives in a static library, `podclass_core`, linked by both the server and the **GoogleTest** suite. Errors are values (`Result<T>`). Background work runs in a `CancellableJob` built on `std::jthread` and `std::stop_token`, which is the basis of the tutor's interrupt feature. **GitHub Actions** builds and tests everything on Windows MSVC and Linux GCC on every push.

## 3. The workflow — a developer's day

```text
git pull
cd backend
cmake --preset dev          # once, or after CMake changes
cmake --build --preset dev
ctest --preset dev
git commit && git push      # CI repeats this on Windows + Linux
```

## 4. Technology recap

| Area | Choice | One-line reason |
| :--- | :--- | :--- |
| Compiler | MSVC (VS 2026 Build Tools), C++20 | The developer's platform; CI also checks GCC for portability |
| Build | CMake presets + Ninja | One command; fast incremental builds |
| Packages | vcpkg manifest + baseline | Reproducible versions, built with our compiler |
| Tests | GoogleTest + CTest | Industry standard; each test reported separately |
| Errors | `Result<T>` | Expected failures visible in signatures; C++20-compatible |
| Concurrency | `std::jthread` + `std::stop_token` | Safe joins and cooperative cancellation |
| CI | GitHub Actions | Proves the Windows build on every push |

## 5–6. Files created in this task

```text
docs/PHASE_1_REVIEW.md
docs/learning/phase-1-task-4.md
.github/workflows/backend.yml       # + verify-env.ps1 step, VCPKG_ROOT fix
docs/setup/windows-11.md            # + bundled-vcpkg troubleshooting row
```

## 7. Important ideas

- **Reproducibility has three layers:** pinned tool versions (minimums in `verify-env.ps1`), pinned library versions (vcpkg baseline), and the same commands everywhere (presets).
- **Environment surprises are real.** The VS developer shell silently changes `VCPKG_ROOT`. We found it only because CI printed the value. Lesson: make your scripts print what they find, not just pass or fail.
- **Honest sign-off.** CI's Windows machine isn't "a clean Windows 11 PC after following the guide", so the criterion is marked "✅ with note" until your own run.

## 8–9. Run it, and the expected output

The CI log for `verify-env.ps1` (run 47389205291):

```text
PowerShell 5.1.26100.33822 on Microsoft Windows NT 10.0.26100.0
[OK  ] MSVC (VS)      C++ tools installed: C:\Program Files\Microsoft Visual Studio\18\Enterprise (version 18.12.1)
[OK  ] cl.exe         19.52.37029 (this shell is a Developer shell)
[OK  ] CMake          4.5.0
[OK  ] Ninja          1.13.2
[OK  ] Git            2.56.1
[OK  ] VCPKG_ROOT     C:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\vcpkg
[OK  ] vcpkg          vcpkg package management program version 2026-10-29-...
[OK  ] Node.js        22.23.5
[OK  ] npm            10.9.9
[WARN] VS Code        not on PATH (optional). ...
All required tools found. Warnings: 1.
```

## 10. Common problems found in Phase 1

See [PHASE_1_REVIEW.md §5](../PHASE_1_REVIEW.md#5-findings-during-phase-1). The memorable ones: the wrong vcpkg port name, the VS shell overriding `VCPKG_ROOT`, and PowerShell 5.1 aborting on stderr.

## 11. Testing summary

37 unit tests, run on MSVC, GCC and Clang, plus ThreadSanitizer (×50), ASan/UBSan, clang-format and a Windows `verify-env.ps1` run.

## 12. What comes next — Phase 2

A **console prototype**: paste notes → Gemini returns a JSON lesson (validated against a schema) → each segment's `spoken_text` is split into sentences → TTS → a WAV file. It's the first use of the network (`cpp-httplib` + OpenSSL), JSON (`nlohmann-json`), logging (`spdlog`), and the first provider interface (`ILLMProvider`).

## 13. GitHub workflow

Commit: `docs(phase-1): Phase 1 review and sign-off; verify-env.ps1 runs in Windows CI`, pushed to `main`.

---

### Interview questions covering Phase 1

1. *How do you guarantee reproducible C++ builds?* → CMake presets, vcpkg manifest with a pinned baseline, and CI on a clean runner.
2. *How do you test Windows-specific code if you don't develop on Windows?* → A Windows CI runner. Here it also caught that the VS shell overrides `VCPKG_ROOT`.
3. *What's the hardest bug-class in your backend and how do you guard against it?* → Data races in cancellation code: cooperative `stop_token`, mutex-guarded state, and ThreadSanitizer with repeated runs.
4. *Why warnings as errors?* → Warnings often point at real bugs (narrowing, shadowing, ignored results). Making them errors keeps the codebase at zero warnings.
