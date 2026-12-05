# Windows 11 Development Setup

This guide installs everything PodClass needs on a **Windows 11** PC, then checks the result with [`scripts/verify-env.ps1`](../../scripts/verify-env.ps1).

- **Time:** about 45–60 minutes, mostly downloads (Build Tools is several GB).
- **You need:** an administrator account and about 15 GB of free disk space.
- **Last checked:** 4 December 2026.

| # | Tool | Why PodClass needs it | Minimum |
| :--- | :--- | :--- | :--- |
| 1 | Visual Studio Build Tools, "Desktop development with C++" | MSVC compiler for the C++20 backend, plus the Windows SDK | MSVC with C++20 (VS 2022 17.x or VS 2026) |
| 2 | CMake | Generates the build | 4.0 |
| 3 | Ninja | Fast build runner used by our CMake preset | any recent |
| 4 | Git | Version control, and vcpkg is installed with it | 2.40 |
| 5 | vcpkg | Downloads and builds the C++ libraries (cpp-httplib, nlohmann/json, SQLiteCpp, spdlog, GoogleTest) | current `master` |
| 6 | Node.js LTS (with npm) | The React + TypeScript frontend (Phase 4) | 22 |
| 7 | VS Code + extensions | Editor (optional but recommended) | — |

```mermaid
flowchart LR
    W["winget<br/>(Windows package manager)"] --> BT["VS Build Tools<br/>MSVC + Windows SDK"]
    W --> CM["CMake 4.x"] & NJ["Ninja"] & GT["Git"] & ND["Node.js LTS"] & VC["VS Code"]
    GT --> VP["vcpkg<br/>git clone + bootstrap"]
    VP --> ENV["VCPKG_ROOT<br/>user environment variable"]
    BT & CM & NJ & ENV & ND --> CHK["scripts/verify-env.ps1<br/>all OK → exit code 0"]
```

---

## 0. Open the right terminal

Use **Windows Terminal → PowerShell**. For steps 1–3, right-click it and choose **Run as administrator** (installers need it). Check that `winget` exists:

```powershell
winget --version
```

If it's missing, install **App Installer** from the Microsoft Store (it includes winget).

---

## 1. Visual Studio Build Tools (MSVC compiler)

```powershell
winget install --id Microsoft.VisualStudio.BuildTools -e --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

- `Microsoft.VisualStudio.BuildTools` is the winget package for **Visual Studio Build Tools 2026** (version 18.x at the time of writing).
- `--override` passes options straight to the Visual Studio installer. `Microsoft.VisualStudio.Workload.VCTools` is the **"Desktop development with C++"** workload. `--includeRecommended` adds its recommended components: the MSVC x64/x86 build tools, the Windows 11 SDK, C++ CMake tools, AddressSanitizer and a bundled vcpkg. We use our own vcpkg clone (step 4) instead of the bundled one, so the version is under our control.
- If you already have **Visual Studio 2022 or 2026 Community** with "Desktop development with C++", skip this step; that works too.

**Licence note:** Microsoft staff state that *"If you can use the Visual Studio Community for free, you can also use the Build Tools with a valid free license."* Visual Studio Community is free for individual developers and for open-source projects, so a student building PodClass (MIT-licensed) qualifies. A company beyond the Community limits needs a paid Visual Studio licence. Separately, since August 2022 anyone may use Build Tools *"for compiling open-source C++ dependencies from source without requiring a Visual Studio license"*. Gate G1 tracks reading the current Community licence terms themselves.

**Developer PowerShell.** The compiler `cl.exe` is not on the normal PATH. To build C++, open **Start → "Developer PowerShell for VS"**, which sets up `cl.exe`, the SDK and the linker. VS Code's CMake Tools extension does the same automatically when you pick the "Visual Studio Build Tools … amd64" kit.

---

## 2. CMake and Ninja

```powershell
winget install --id Kitware.CMake -e
winget install --id Ninja-build.Ninja -e
```

Visual Studio ships its own CMake and Ninja, but only inside the Developer shell, and its CMake can lag behind. Installing them separately gives the same versions everywhere. Our `CMakePresets.json` (next task) uses the **Ninja** generator.

---

## 3. Git, Node.js LTS, VS Code

```powershell
winget install --id Git.Git -e
winget install --id OpenJS.NodeJS.LTS -e
winget install --id Microsoft.VisualStudioCode -e
```

Then **close and reopen the terminal**, so the updated PATH is picked up.

Set your Git identity once (use the email linked to your GitHub account):

```powershell
git config --global user.name  "Your Name"
git config --global user.email "you@example.com"
git config --global core.autocrlf true   # Windows line endings in the editor, LF in the repo
```

---

## 4. vcpkg (C++ package manager)

Install vcpkg in a short path **without spaces**: long paths break some library builds.

```powershell
cd C:\
git clone https://github.com/microsoft/vcpkg.git C:\dev\vcpkg
cd C:\dev\vcpkg
.\bootstrap-vcpkg.bat -disableMetrics
```

`bootstrap-vcpkg.bat` downloads the `vcpkg.exe` tool. `-disableMetrics` turns off vcpkg's usage telemetry.

Set `VCPKG_ROOT` **permanently** for your user and add it to PATH:

```powershell
[Environment]::SetEnvironmentVariable("VCPKG_ROOT", "C:\dev\vcpkg", "User")
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
[Environment]::SetEnvironmentVariable("Path", "C:\dev\vcpkg;$userPath", "User")
```

Close and reopen the terminal, then check:

```powershell
$env:VCPKG_ROOT      # C:\dev\vcpkg
vcpkg version
```

Why `VCPKG_ROOT` matters: our CMake preset finds vcpkg's toolchain file at `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`. This keeps your local path out of the repository, so the same preset works on any machine.

**How PodClass uses vcpkg ("manifest mode").** The backend lists its libraries in `backend/vcpkg.json` with a `builtin-baseline` (a vcpkg Git commit). CMake installs exactly those versions on the first configure. Nobody runs `vcpkg install` by hand, and everyone gets the same versions.

---

## 5. VS Code extensions (optional)

```powershell
code --install-extension ms-vscode.cpptools
code --install-extension ms-vscode.cmake-tools
code --install-extension dbaeumer.vscode-eslint
```

---

## 6. Verify everything

From the root of your PodClass clone, in a **normal** (non-admin) PowerShell:

```powershell
cd C:\path\to\PodClass
powershell -ExecutionPolicy Bypass -File .\scripts\verify-env.ps1
```

`-ExecutionPolicy Bypass` applies to this one run only. Windows blocks unsigned scripts by default, and this avoids changing that setting system-wide.

### Expected output (all installed)

```text
PodClass environment check
PowerShell 5.1.26100.xxxx on Microsoft Windows NT 10.0.26100.0

[OK  ] MSVC (VS)      C++ tools installed: C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools (version 18.x)
[WARN] cl.exe         not on PATH in this shell. Normal outside "Developer PowerShell for VS"; open that shell to build.
[OK  ] CMake          4.x.y
[OK  ] Ninja          1.13.x
[OK  ] Git            2.5x.y
[OK  ] VCPKG_ROOT     C:\dev\vcpkg
[OK  ] vcpkg          vcpkg package management program version 2026-xx-xx-...
[OK  ] Node.js        2x.y.z
[OK  ] npm            1x.y.z
[OK  ] VS Code        1.xxx.y

All required tools found. Warnings: 1.
```

Exact versions will differ; what matters is **no `[FAIL]` lines and exit code 0**. Check the exit code with `$LASTEXITCODE` (0 = pass, 1 = something missing). Run the script inside **Developer PowerShell for VS** and the `cl.exe` line turns `[OK]` too.

---

## 7. Common problems

| Symptom | Cause | Fix |
| :--- | :--- | :--- |
| `winget` not recognised | App Installer missing or outdated | Update **App Installer** from the Microsoft Store |
| `... cannot be loaded because running scripts is disabled` | Execution policy is Restricted | Run with `powershell -ExecutionPolicy Bypass -File ...` as shown, or once: `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned` |
| Tool installed but `[FAIL] not found on PATH` | Terminal opened before the install | Close **all** terminals and VS Code, then reopen |
| `[FAIL] CMake 3.x is older than required 4.0` | An older CMake (e.g. VS's or Strawberry Perl's) comes first on PATH | `where.exe cmake` shows the order; uninstall the old one or move `C:\Program Files\CMake\bin` up in PATH |
| `[FAIL] MSVC (VS)` but Visual Studio is installed | The C++ workload wasn't selected | Open **Visual Studio Installer → Modify →** tick "Desktop development with C++" |
| `cl.exe` not found when building | Normal PowerShell, not the Developer one | Use **Developer PowerShell for VS**, or let VS Code CMake Tools select the MSVC kit |
| vcpkg build fails with path errors | vcpkg or the repo in a long path or a path with spaces | Keep both short, e.g. `C:\dev\vcpkg` and `C:\dev\PodClass` |
| In **Developer PowerShell for VS**, `$env:VCPKG_ROOT` shows `...\Microsoft Visual Studio\18\...\VC\vcpkg` | The VS developer environment sets `VCPKG_ROOT` to Visual Studio's bundled vcpkg (seen on the CI runner) | Either copy works: library versions come from the `builtin-baseline` in `vcpkg.json`, not from the vcpkg copy. To use your own clone in that shell: `$env:VCPKG_ROOT = "C:\dev\vcpkg"` |
| `VCPKG_ROOT` empty after setting it | The current terminal keeps the old environment | Reopen the terminal; `SetEnvironmentVariable(..., "User")` only affects new processes |
| Corporate antivirus slows builds massively | Real-time scanning of build folders | Ask IT to exclude `C:\dev\` (don't disable protection yourself) |

---

## 8. What this does *not* install yet

- **OpenSSL:** vcpkg builds it as a dependency of `cpp-httplib[openssl]` in Phase 2/3.
- **Android Studio / JDK:** Phase 10 (Capacitor Android builds).
- **Xcode:** iOS builds need a Mac with Xcode; they can't be done on Windows (see the README's Platform Honesty note).
- **AI models** (sherpa-onnx voices, Whisper, GGUF): downloaded in the phase that uses them, after their licence is checked ([LICENCE_INVENTORY.md](../../LICENCE_INVENTORY.md)).

---

## 9. Your first live Gemini call (Phase 2)

1. Create a free API key at <https://aistudio.google.com/apikey> (Google account needed). Free-tier prompts may be used by Google to improve its products, so don't paste private notes while testing.
2. Copy `backend\.env.example` to `backend\.env` and set `GEMINI_API_KEY=...`. Git ignores `backend\.env`.
3. In **Developer PowerShell for VS**:

```powershell
cd C:\dev\PodClass\backend
cmake --build --preset dev
.\build\dev\podclass-cli.exe config
.\build\dev\podclass-cli.exe ask "Explain Newton's second law in two sentences."
.\build\dev\podclass-cli.exe ask --json "Explain gradient descent."
```

`config` prints `GEMINI_API_KEY=(set)`, never the key itself. If you get `HTTP 404: model not found`, set `PODCLASS_GEMINI_MODEL` in `.env` to a model listed as free on [Google's pricing page](https://ai.google.dev/gemini-api/docs/pricing).

---

## Sources

- winget package for Visual Studio Build Tools 2026: <https://winstall.app/apps/Microsoft.VisualStudio.BuildTools>
- Build Tools workload and component IDs (VCTools, recommended components): <https://learn.microsoft.com/visualstudio/install/workload-component-id-vs-build-tools>
- Build Tools licensing follows Visual Studio Community (Microsoft Q&A, accepted staff answer): <https://learn.microsoft.com/en-us/answers/a/757679>
- Build Tools licence update for open-source C++ dependencies (Aug 2022): <https://devblogs.microsoft.com/cppblog/updates-to-visual-studio-build-tools-license-for-c-and-cpp-open-source-projects/>
- vcpkg telemetry and `-disableMetrics`: <https://learn.microsoft.com/vcpkg/about/privacy>
- vcpkg getting started (clone, bootstrap, `VCPKG_ROOT`, presets): <https://learn.microsoft.com/vcpkg/get_started/get-started>
- vcpkg manifest mode and versioning: <https://learn.microsoft.com/vcpkg/users/versioning>
- PowerShell execution policies: <https://learn.microsoft.com/powershell/module/microsoft.powershell.core/about/about_execution_policies>
