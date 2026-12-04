# Phase 1, Task 1 — Windows 11 Toolchain and `verify-env.ps1`

Study notes in the 13-step teaching format.

---

## 1. The concept — "What is a toolchain, and why check it with a script?"

A **toolchain** is the set of programs that turns source code into a running program. For C++ that means a **compiler** (MSVC's `cl.exe`), a **linker**, the **Windows SDK** (headers and libraries for talking to Windows), a **build-system generator** (CMake), a **build runner** (Ninja) and a **package manager** for libraries (vcpkg). The frontend needs **Node.js** and **npm**.

If one piece is missing or too old, the errors appear much later and look unrelated ("cannot open include file", "unknown CMake command"). A **verification script** checks every piece up front and reports in plain words. This is called *fail fast*: catch the problem at the cheapest moment.

## 2. The architecture — how the tools fit together

```mermaid
flowchart LR
    SRC["C++ source + CMakeLists.txt<br/>+ vcpkg.json"] --> CM["CMake<br/>(configure)"]
    VP["vcpkg toolchain file<br/>$VCPKG_ROOT"] --> CM
    CM -- "writes build.ninja" --> NJ["Ninja<br/>(build)"]
    NJ -- "calls" --> CL["cl.exe + link.exe<br/>(MSVC)"]
    SDK["Windows SDK"] --> CL
    CL --> EXE["podclass_server.exe<br/>tests.exe"]
```

- **CMake doesn't compile anything.** It reads `CMakeLists.txt` and *generates* build files (here, `build.ninja`).
- **Ninja** reads `build.ninja` and runs the compiler on only the files that changed.
- **vcpkg** plugs into CMake through its **toolchain file**, so `find_package(spdlog)` finds a library vcpkg built.

## 3. The workflow

1. Install with **winget** (Windows' command-line package manager): Build Tools, CMake, Ninja, Git, Node.js, VS Code.
2. Clone and bootstrap **vcpkg**; set `VCPKG_ROOT` permanently.
3. Reopen the terminal (new processes see the new PATH).
4. Run `scripts/verify-env.ps1` → every line `[OK]` → exit code 0.
5. Paste the output into the task log, as proof of the environment.

## 4. The technology

| Tool | Role | Interview one-liner |
| :--- | :--- | :--- |
| MSVC | Compiler + linker | Microsoft's C++ compiler; supports C++20 with `/std:c++20` |
| Windows SDK | System headers/libs | Lets the program call Windows APIs (sockets, files) |
| CMake | Build generator | One description of the build, generates for any build tool |
| Ninja | Build runner | Minimal and very fast incremental builds |
| vcpkg | C++ package manager | Builds libraries from source with our compiler, pinned by a baseline commit |
| winget | OS package manager | Scriptable, repeatable installs |
| PowerShell | Shell + scripting | Objects, not text; built into Windows |

## 5. Folder and files

```text
docs/setup/windows-11.md         # step-by-step install guide
scripts/verify-env.ps1           # the checker
docs/learning/phase-1-task-1.md  # this page
```

## 6. Complete code

See [`scripts/verify-env.ps1`](../../scripts/verify-env.ps1) (about 170 lines, commented) and the guide [`docs/setup/windows-11.md`](../setup/windows-11.md).

## 7. The important code explained

**a) Strict mode and error behaviour**

```powershell
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Continue'
```

Strict mode turns typos in variable names into errors instead of silent `$null`s. `'Continue'` (not `'Stop'`) matters because `cl.exe` prints its banner to **stderr**. In Windows PowerShell 5.1, `2>&1` turns that into an error record, which would abort a script running with `'Stop'`.

**b) Finding Visual Studio without guessing paths: `vswhere`**

```powershell
& $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath
```

`vswhere.exe` is Microsoft's official locator. `-products *` includes Build Tools, which the default search skips. `-requires …VC.Tools.x86.x64` only matches installs that actually have the C++ compiler.

**c) Comparing versions correctly**

```powershell
if ($Text -match '(\d+\.\d+(\.\d+)?)') { return [version]$Matches[1] }
...
elseif ($Minimum -and $ver -lt $Minimum)
```

Compare `[version]` objects, not strings: as strings, `"10.0" -lt "9.0"` is **true**, but as versions it's false.

**d) A machine-readable result**

```powershell
exit 0   # all good
exit 1   # something failed
```

Humans read the colours; scripts and CI read the **exit code** (`$LASTEXITCODE` in PowerShell, `$?` in bash).

**e) Windows quirks handled**

- `npm` is a `.cmd` shim on Windows. Calling `npm.cmd` avoids `npm.ps1`, which a Restricted execution policy blocks.
- `${env:ProgramFiles(x86)}` is checked before use, so the script doesn't crash on machines where it isn't defined.
- The file is pure **ASCII**: Windows PowerShell 5.1 misreads UTF-8 files that have no BOM.

## 8. Run it

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\verify-env.ps1
$LASTEXITCODE
```

## 9. Expected output

All lines `[OK]`, except `cl.exe` shows `[WARN]` outside the Developer shell, then `All required tools found.` and exit code `0`. The full sample is in [the guide §6](../setup/windows-11.md#6-verify-everything).

What I actually ran: the script was tested here under **PowerShell 7.7 on Linux**, with 0 parse errors. It correctly reported an old CMake (3.28 < 4.0), a missing vcpkg and a missing MSVC (FAIL, exit 1), and passed the `VCPKG_ROOT` check when it pointed at a valid folder. Windows-only checks (vswhere, `cl.exe`) need your run on Windows.

## 10. Common problems

See the table in [the guide §7](../setup/windows-11.md#7-common-problems). The three you'll most likely meet: an **old terminal with a stale PATH** (reopen it), the **wrong CMake first on PATH** (`where.exe cmake`), and a **Restricted execution policy** (`-ExecutionPolicy Bypass`).

## 11. Test the feature

| Test | How | Expected |
| :--- | :--- | :--- |
| Happy path | Run after installing everything | exit 0 |
| Missing tool | Temporarily `$env:VCPKG_ROOT = ''` in the session, then run | `[FAIL] VCPKG_ROOT`, exit 1 |
| Too-old tool | (Simulated on Linux with CMake 3.28) | `[FAIL] CMake 3.28.3 is older than required 4.0` |
| Syntax | `[System.Management.Automation.Language.Parser]::ParseFile(...)` | 0 parse errors |

## 12. How it connects to the next module

Task 2 creates the `backend/` project: `CMakeLists.txt`, `CMakePresets.json` (Ninja + the vcpkg toolchain from `VCPKG_ROOT`), `vcpkg.json` with a pinned `builtin-baseline`, and one passing GoogleTest. Every tool verified here is used there.

## 13. GitHub workflow

```powershell
git pull
# after a successful run, nothing to commit: the script doesn't change files
```

My commit: `feat(phase-1): Windows 11 setup guide and verify-env.ps1 environment check`, pushed to `main`.

---

### Interview questions

1. *What's the difference between CMake and Ninja?* → CMake generates build files from a portable description; Ninja executes them quickly. CMake can also generate Visual Studio solutions or Makefiles.
2. *Why vcpkg and not copying libraries into the repo?* → Pinned, reproducible versions built with *our* compiler settings; no binaries in Git; easy upgrades by moving the baseline.
3. *Why an environment variable for vcpkg's path?* → The repo stays machine-independent; each developer or CI agent sets `VCPKG_ROOT` to wherever vcpkg is.
4. *How do you make a script usable by CI?* → Meaningful exit codes, no interactive prompts, idempotent (safe to run repeatedly).
5. *Why compare versions as `[version]` and not strings?* → String comparison is lexicographic: "10" < "9".
