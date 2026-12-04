# Phase 0, Task 8 — Choosing the Libraries and Tools (TECH_STACK.md)

Study notes in the 13-step teaching format.

---

## 1. The concept — "What is a tech stack and how do you pick one?"

The tech stack is every library, tool and runtime the project depends on. Good choices are **boring, well-maintained, licence-safe, and easy to build on your platform**. For each one, ask: Does it do exactly what we need? Can I build it on Windows with MSVC? Is it maintained? What's the licence? Can I swap it out later?

## 2. The architecture result

```text
Frontend:  React 19.3 + TypeScript 7.0 + Vite 8.4 + KaTeX     (Vitest, Playwright)
Mobile:    Capacitor 8 (Android on Windows; iOS needs macOS + Xcode 26)
Backend:   C++20 / MSVC
           cpp-httplib 0.69 (server + SSE + HTTPS client, OpenSSL)
           nlohmann/json 3.12 + json-schema-validator
           SQLiteCpp 3.3.3 (SQLite 3.49.2) → libpqxx later
           spdlog 1.17 · GoogleTest/gMock 1.18
           sherpa-onnx · Tesseract 5
Build:     CMake 4.4 + Ninja + presets · vcpkg manifest mode · GitHub Actions (Windows)
```

## 3. The workflow it enables

```powershell
cmake --preset dev        # vcpkg installs dependencies automatically
cmake --build --preset dev
ctest --preset dev        # GoogleTest unit + integration tests
cd ../frontend; npm ci; npm run dev
```

## 4. Key decisions and why

| Decision | Why | Alternative |
| :--- | :--- | :--- |
| **cpp-httplib** | One header does server + SSE + HTTPS client; official SSE and LLM-streaming guides | Drogon (async, more complex) |
| **vcpkg manifest mode** | Microsoft's tool, integrates with MSVC/CMake via one toolchain file, versions pinned by baseline | Conan |
| **nlohmann/json + schema validator** | Readable API; validates LLM output against `lesson.schema.json` | simdjson (faster, harder) |
| **SQLiteCpp** | RAII wrapper over SQLite: zero-setup database file | Raw SQLite C API |
| **GoogleTest + gMock** | Mock providers make the tutor logic testable without network calls | Catch2 |
| **TypeScript 7.0** | Native compiler, ~10× faster; React needs no language-server plugins | TS 6.0 (one-line rollback) |
| **CMake presets** | One command configures with the right compiler flags and toolchain | Long command lines |

## 5–6. Files created

```text
TECH_STACK.md                     # stack, versions, rationale, configs, folder layout
docs/adr/0005-http-library.md     # decision record
docs/learning/phase-0-task-8.md   # these notes
```

## 7. Important ideas explained

- **Blocking vs async servers.** cpp-httplib gives each connection a thread from a pool. That's simple, but one SSE stream holds one thread. Async servers (Drogon) use an event loop and scale further, but the code is harder. We chose simplicity and **isolated** the transport layer so we can switch later.
- **Reproducible builds.** `builtin-baseline` in `vcpkg.json` and `package-lock.json` mean everyone gets the same versions.
- **`/utf-8` on MSVC.** Without it, Hindi string literals can be mis-encoded on Windows.
- **`/W4 /WX`.** All warnings are on and treated as errors, which catches bugs early.
- **No `std::expected` assumption.** We write our own `Result<T>` so the code works with MSVC's C++20 mode.

## 8–9. Running it

Nothing to build yet. Phase 1 installs the toolchain and creates the CMake skeleton exactly as described in `TECH_STACK.md` §2.3–2.4.

## 10. Common problems (to expect in Phase 1)

- **`VCPKG_ROOT` not set** → CMake can't find the toolchain file. Set it in your PowerShell profile.
- **Wrong terminal** → use "Developer PowerShell for VS", so `cl.exe` and Ninja are on PATH.
- **OpenSSL not found by cpp-httplib** → enable the `openssl` feature of the vcpkg port.

## 11. Testing

Versions read from official release pages on 4 Dec 2026. Both JSON config examples parse, and the stack diagram renders with `mmdc`.

## 12. What comes next

**Phase 0, Task 9:** `SECURITY_AND_PRIVACY.md`. It collects the threat model, upload validation, secret handling, prompt-injection defences, and the privacy rules from Tasks 4–7 in one place.

## 13. Git workflow

Commit: `docs(phase-0): define tech stack and record HTTP library ADR`.

---

### Likely interview questions

- *Why cpp-httplib and not Boost.Beast?* — Beast is powerful but low-level. cpp-httplib gives REST, SSE and an HTTPS client in one header, with official streaming examples. The trade-off (thread per connection) is acceptable at our scale, and transport is isolated so we can migrate.
- *How do you manage C++ dependencies?* — vcpkg manifest mode: dependencies in `vcpkg.json`, versions pinned with a baseline commit, installed automatically by CMake.
- *How do you test code that calls an AI API?* — gMock implementations of `ILLMProvider`, `ITTSEngine` and the other interfaces return canned responses, so unit tests are fast, free and deterministic.
- *Why TypeScript on the frontend?* — The API types mirror the backend contracts, so mismatches show up at compile time instead of in production.
