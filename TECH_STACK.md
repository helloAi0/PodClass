# PodClass Tech Stack

The concrete libraries, tools and versions used to build PodClass. AI and speech engine choices live in [TECHNOLOGY_COMPARISON.md](TECHNOLOGY_COMPARISON.md); this file covers **everything else** we compile, install or depend on.

*Checked: 4 December 2026.* Versions marked with a date were read from the project's official page on that day. The exact versions used are **pinned** by `vcpkg.json` (`builtin-baseline`) and `package-lock.json` when each phase starts, and recorded in `PROJECT_STATUS.md`.

Licences marked **†** were confirmed from each project's own licence file in [LICENCE_INVENTORY.md](LICENCE_INVENTORY.md) (Phase 0, Task 10); all matched.

---

## 1. Stack at a Glance

```mermaid
flowchart TB
    subgraph FE["Frontend (frontend/)"]
        R["React 19.3 + TypeScript 7.0"]
        V["Vite 8.4 (dev server + build)"]
        K["KaTeX (math rendering)"]
        T1["Vitest + Playwright (tests)"]
    end
    subgraph MOB["Mobile (mobile/)"]
        C["Capacitor 8<br/>Android (Windows) · iOS (macOS + Xcode 26)"]
    end
    subgraph BE["Backend (backend/) — C++20, MSVC"]
        H["cpp-httplib 0.69<br/>HTTP server + SSE + HTTPS client"]
        J["nlohmann/json 3.12 + json-schema-validator"]
        S["SQLiteCpp 3.3.3 (SQLite 3.49.2)"]
        L["spdlog 1.17"]
        G["GoogleTest 1.18 + gMock"]
        O["OpenSSL 3 (TLS for provider calls)"]
        SP["sherpa-onnx · Tesseract 5<br/>(speech & OCR, ADRs 0002–0004)"]
    end
    subgraph TOOLS["Build & Tooling"]
        CM["CMake 4.x + Ninja + presets"]
        VC["vcpkg (manifest mode)"]
        N["Node.js LTS (≥ 22)"]
        GH["Git + GitHub Actions"]
    end
    FE --> BE
    MOB --> FE
    TOOLS --> BE
    TOOLS --> FE
```

---

## 2. C++ Backend

### 2.1 Choosing the HTTP library (the most important choice)

The server must serve REST, stream **Server-Sent Events** (ARCHITECTURE.md §4), serve audio with `Range`, and make **HTTPS calls** to Gemini and Groq. Ideally it builds easily with MSVC through vcpkg and is simple enough to learn from.

| Library | Model | SSE | HTTPS client built in | Ease of learning | Notes (checked 4 Dec 2026) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **cpp-httplib** | Blocking, thread pool | ✅ Official SSE cookbook: `set_chunked_content_provider("text/event-stream", …)` with disconnect detection via `req.is_connection_closed()` [SSE recipe][httplib-sse] | ✅ Same library (with OpenSSL) | ★★★ single header | **v0.69.0, released 29 Nov 2026** [Releases][httplib-rel]; has an official "LLM app" tutorial streaming tokens over SSE [Tutorial][httplib-llm]; MIT † |
| Drogon | Async, event loop | Possible via streaming responses | ✅ (`HttpClient`) | ★★ framework with its own conventions | **v1.9.14** latest [Releases][drogon-rel]; "C++14/17/20"; MIT † |
| Crow | Async (Asio) | Not built in | ❌ | ★★★ Flask-like | v1.3.3 security-fix release [Crow update][crow]; BSD-3 † |
| Boost.Beast | Low-level async | Build it yourself | ✅ (low-level) | ★ steep | Part of Boost (1.92 current) [Boost][boost]; BSL-1.0 † |

**Decision: cpp-httplib** for both the server and the outgoing HTTPS client.

- **One header, one dependency** covers serving REST/SSE and calling Gemini/Groq, which keeps the Windows build simple.
- **Official SSE and LLM-streaming examples** match our exact use case.
- **Trade-off:** it is blocking, so each open SSE connection holds a worker thread ("each open SSE connection holds a worker thread… configure the thread pool" [SSE recipe][httplib-sse]). That's fine for a personal/class-scale server. We size the pool explicitly (`new httplib::ThreadPool(n, max_queue)`).
- **Escape hatch:** the transport layer is isolated (ARCHITECTURE.md §3), so controllers never touch `httplib::` types. If we outgrow the thread model, only the transport layer moves to Drogon.

See [ADR 0005](docs/adr/0005-http-library.md).

### 2.2 Backend libraries

| Purpose | Library | Version (checked) | Licence | Why |
| :--- | :--- | :--- | :--- | :--- |
| HTTP server, SSE, HTTPS client | **cpp-httplib** | 0.69.0 (29 Nov 2026) [rel][httplib-rel] | MIT † | §2.1 |
| TLS | **OpenSSL 3** (via vcpkg) | pinned by baseline | Apache-2.0 † | Required by cpp-httplib for HTTPS |
| JSON | **nlohmann/json** | 3.12.0 (11 Apr 2025) [Releases][nlohmann] | MIT † | De-facto standard, readable API, ideal for teaching |
| JSON Schema validation | **pboettch/json-schema-validator** | v2 (draft-7) [README][jsv] | MIT † | Validates LLM lesson JSON (ARCHITECTURE.md §8) on top of nlohmann/json. README calls it "work in progress" → fallback: **valijson** |
| SQLite access | **SQLiteCpp** | 3.3.3, bundles SQLite 3.49.2 [Releases][sqlitecpp] | MIT † | Thin RAII wrapper; SQLite itself is public domain |
| PostgreSQL (Phase 10) | libpqxx | chosen in Phase 10 | BSD-3 † | Behind the same repository interface |
| Logging | **spdlog** | 1.17.0 [Releases][spdlog] | MIT † | Fast, structured, header-only option |
| Unit tests + mocks | **GoogleTest / gMock** | 1.18.x, requires C++17+ [README][gtest] | BSD-3 † | gMock gives mock `ILLMProvider`/`ITTSEngine` for tests |
| Speech (TTS, STT, VAD) | **sherpa-onnx** | **v2.0.3** (prebuilt C library, Task 5) | Apache-2.0 | ADRs 0002, 0003; integrated via prebuilt release or CMake `FetchContent` (decided in the Phase 2 spike) |
| OCR (offline) | **Tesseract 5** (`libtesseract`) | pinned in Phase 7 | Apache-2.0 | ADR 0004 |

**Language standard:** C++20 (`std::jthread`/`std::stop_token` for cancellation, concepts, `std::span`, designated initialisers). C++23's `std::expected` is not assumed; a small `Result<T>` type is written in Phase 1 instead.

### 2.3 Build system and package manager

| Tool | Version (checked) | Role |
| :--- | :--- | :--- |
| **MSVC** (Visual Studio Build Tools, "Desktop development with C++") | Latest, C++20 mode | Primary Windows compiler |
| **CMake** | 4.x; minimum 3.25 in `CMakeLists.txt` (presets v6). Latest announced: 4.4.2 (3 Aug 2026) [Announcement][cmake]; tested with 4.5.1 from PyPI | Build description; `CMakePresets.json` for one-command builds |
| **Ninja** | Bundled with Visual Studio, or `winget install Ninja-build.Ninja` | Fast generator |
| **vcpkg** (manifest mode) | Baseline pinned per phase | Installs C++ dependencies per project into `vcpkg_installed/` [vcpkg + CMake][vcpkg] |

**Why vcpkg over Conan?** It is Microsoft's own tool, integrates with Visual Studio and CMake through one toolchain file, and has ports for every library above. Manifest mode with a `builtin-baseline` gives reproducible versions [vcpkg manifest mode][vcpkg].

**Pinned (Phase 1, Task 2):** [`backend/vcpkg.json`](backend/vcpkg.json) uses `builtin-baseline` **`ce8bee37fe721f950c78224cda5983aef6626ad5`** (vcpkg `master`, 4 Dec 2026). At this baseline the ports are: `gtest` 1.18.0, `cpp-httplib` 0.69.0 (features `openssl`, `zlib`, `brotli`, `zstd`), `nlohmann-json` 3.12.0, `json-schema-validator` 2.4.0, `sqlitecpp` 3.3.3, `spdlog` 1.17.0.

**Correction found while pinning:** the schema validator's vcpkg port is called **`json-schema-validator`**, not `nlohmann-json-schema-validator`.

Dependencies are added to `vcpkg.json` **in the task that first uses them**, so each one is justified and tested when it arrives. Phase 1 started with only `gtest`; Phase 2 Task 1 added `nlohmann-json`; Task 2 added `cpp-httplib` with only the `openssl` feature (default features `brotli`, `zlib`, `zstd` turned off to keep the build small); Task 3 added `json-schema-validator`.

```json
{
  "name": "podclass-backend",
  "version-semver": "0.1.0",
  "dependencies": [
    "gtest",
    "nlohmann-json",
    "json-schema-validator",
    { "name": "cpp-httplib", "default-features": false, "features": ["openssl"] }
  ],
  "builtin-baseline": "ce8bee37fe721f950c78224cda5983aef6626ad5"
}
```

`sqlitecpp` was added in Phase 3 Task 2. Planned: `spdlog` (Phase 3, with request logging).

[`backend/CMakePresets.json`](backend/CMakePresets.json) defines `dev` (Debug) and `release` configure, build and test presets. All use Ninja, `build/<preset>` and the vcpkg toolchain from `$env{VCPKG_ROOT}`. The C++ standard is set in `CMakeLists.txt` (`CMAKE_CXX_STANDARD 20`, extensions off), not in the preset.

Compiler flags: `/W4 /WX /permissive- /utf-8 /Zc:__cplusplus` on MSVC (warnings as errors, standards conformance, UTF-8 source and execution charset, which matters for Hindi text, and a truthful `__cplusplus`). On GCC/Clang: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror`. The flags are applied only to our own targets, through an `INTERFACE` library, never to vcpkg's libraries.

### 2.4 Backend folder layout

```text
backend/
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json
├── src/
│   ├── main.cpp                 # wires everything together
│   ├── transport/               # cpp-httplib server, SSE writer (only place that includes httplib.h)
│   ├── api/                     # controllers: lessons, sessions, podcasts, library, ocr, stt
│   ├── services/                # ExplanationEngine, TutorService, PodcastStudio, LongFormPlanner
│   ├── domain/                  # Lesson, Segment, Session, TutorStateMachine, Result<T>, Error
│   ├── jobs/                    # JobScheduler, CancellationToken, EventHub
│   ├── providers/               # ILLMProvider, ITTSEngine, ISTTEngine, IOCREngine + adapters
│   ├── storage/                 # SQLite repositories, migrations, audio store
│   └── config/                  # build info (generated version header), .env loading, settings validation
├── schemas/                     # lesson.schema.json, ocr.schema.json, podcast.schema.json
└── tests/
    ├── unit/                    # GoogleTest + gMock
    └── integration/             # starts the server on a random port, real HTTP calls
```

---

## 3. Frontend

| Purpose | Choice | Version (checked) | Licence | Why |
| :--- | :--- | :--- | :--- | :--- |
| UI library | **React** | 19.3 (9 Sep 2026) [Blog][react] | MIT † | Component model, huge ecosystem; View Transitions now stable (smooth segment changes) |
| Language | **TypeScript** | 7.0 (8 Jul 2026), native Go port, ~10× faster [Announcement][ts7] | Apache-2.0 † | Typed API client shared with `API_SPECIFICATION.md` |
| Build / dev server | **Vite** | 8.4.1 [Releases][vite] | MIT † | Fast dev server with hot reload; standard for React |
| Runtime for tooling | **Node.js LTS** | v26 "Lithium" is the latest LTS listed [Releases][node]; Capacitor 8 needs ≥ 22 [Capacitor setup][cap-env] | MIT † | Runs Vite, tests, Capacitor CLI |
| Math rendering | **KaTeX** | pinned in Phase 4 | MIT † | Renders `display_text` LaTeX fast and without a server |
| Unit/component tests | **Vitest** + Testing Library | pinned in Phase 4 | MIT † | Same config as Vite |
| End-to-end tests | **Playwright** | pinned in Phase 4 | Apache-2.0 † | Real-browser test of paste → listen → interrupt |
| Lint / format | ESLint + typescript-eslint, Prettier | pinned in Phase 4 | MIT † | Consistent code |

**TypeScript 7 caveat.** TS 7.0 ships no programmatic API yet; tools that need it (like typescript-eslint) use the official `@typescript/typescript6` compatibility package alongside it. Microsoft recommends 7.0 where language-server plugins aren't needed, which is true for a React-only project [Announcement][ts7]. If anything breaks, we drop back to 6.0 by changing one line in `package.json`.

**Audio in the browser:** the standard `HTMLAudioElement` plays each segment URL; a small queue class handles prefetching the next segment and gapless hand-off. Web Audio API is added only if gapless playback needs it (Phase 9).

---

## 4. Mobile

| Item | Choice | Requirement (checked) |
| :--- | :--- | :--- |
| Native wrapper | **Capacitor 8** | Node ≥ 22; Android Studio ≥ 2025.2.1; Android SDK API 24+; **Xcode ≥ 26.0 on macOS for iOS** [Capacitor environment setup][cap-env] |
| PWA | Service worker + web manifest | Plugin chosen in Phase 10 |

Capacitor reuses the exact Vite build output (`dist/`), so no UI code is duplicated.

---

## 5. Developer Tooling and CI

| Tool | Purpose |
| :--- | :--- |
| **Git** + GitHub | Version control, pull requests |
| **VS Code** (C/C++, CMake Tools, ESLint extensions) or Visual Studio | Editing and debugging |
| **clang-format** | C++ formatting (`.clang-format` committed in Phase 1) |
| **clang-tidy** | C++ static analysis in CI (Phase 2+) |
| **GitHub Actions** — `windows-latest` runner | Build + `ctest` for backend; `npm ci && npm test` for frontend; secret scan; bundle check for leaked keys |
| **gitleaks** (or GitHub secret scanning) | Blocks committed secrets (Phase 2+) |

---

## 6. Version Policy

1. **Pin everything**: vcpkg `builtin-baseline`, `package-lock.json`, model files listed with checksums in `models/manifest.json`.
2. **Upgrade deliberately**: one dependency per pull request, with the changelog read and tests green.
3. **Record** exact versions in `PROJECT_STATUS.md` at the end of each phase.
4. **Security patches** (e.g. a cpp-httplib or OpenSSL CVE) are applied immediately, outside the normal cycle.

---

## 7. Risks

| Risk | Mitigation |
| :--- | :--- |
| cpp-httplib thread-per-SSE-connection limits concurrency | Explicit pool size; transport layer isolated; Drogon as migration target |
| json-schema-validator is "work in progress" | Pinned version; schema tests; valijson as fallback |
| TypeScript 7 tooling gaps | `@typescript/typescript6` compatibility package; easy rollback to 6.0 |
| sherpa-onnx / Tesseract builds on MSVC are heavy | Prefer prebuilt binaries; spike in Phase 2 (sherpa-onnx) and Phase 7 (Tesseract) |
| Node LTS dates shift | Any LTS ≥ 22 works; `.nvmrc` / `engines` field pins the major version |

---

### Sources (checked 4 Dec 2026)

[httplib-sse]: https://yhirose.github.io/cpp-httplib/en/cookbook/e01-sse-server/
[httplib-llm]: https://yhirose.github.io/cpp-httplib/en/llm-app/ch03-sse-streaming
[httplib-rel]: https://sourceforge.net/projects/cpp-httplib.mirror/files/v0.52.0/
[drogon-rel]: https://www.github.com/drogonframework/drogon/releases
[crow]: https://opencollective.com/crow/updates/crowcpp-v1-3-3-security-fix
[boost]: https://www.boost.org/users/download/
[nlohmann]: https://json.nlohmann.me/home/releases/
[jsv]: https://github.com/pboettch/json-schema-validator/blob/main/README.md
[sqlitecpp]: https://github.com/SRombauts/SQLiteCpp/releases
[spdlog]: https://www.github.com/gabime/spdlog/releases
[gtest]: https://raw.githubusercontent.com/google/googletest/main/README.md
[cmake]: https://discourse.cmake.org/t/cmake-4-4-2-available-for-download/15770
[vcpkg]: https://learn.microsoft.com/vcpkg/examples/manifest-mode-cmake
[react]: https://react.dev/blog/2026/09/09/react-19-3
[ts7]: https://devblogs.microsoft.com/typescript/announcing-typescript-7-0/
[vite]: https://vite.dev/releases
[node]: https://nodejs.org/about/releases/
[cap-env]: https://capacitorjs.com/docs/v8/getting-started/environment-setup

- cpp-httplib — [SSE server recipe][httplib-sse], [LLM app SSE tutorial][httplib-llm], [Release mirror (lists v0.69.0)][httplib-rel]
- Drogon — [Releases][drogon-rel] · Crow — [v1.3.3 update][crow] · Boost — [Downloads][boost]
- nlohmann/json — [Releases][nlohmann] · json-schema-validator — [README][jsv]
- SQLiteCpp — [Releases][sqlitecpp] · spdlog — [Releases][spdlog] · GoogleTest — [README][gtest]
- CMake — [4.4.2 announcement][cmake] · vcpkg — [Manifest mode with CMake][vcpkg]
- React — [19.3][react] · TypeScript — [7.0][ts7] · Vite — [Releases][vite] · Node.js — [Releases][node]
- Capacitor — [Environment setup (v8)][cap-env]
