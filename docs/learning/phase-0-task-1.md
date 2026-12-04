# Phase 0, Task 1 — How PodClass Works End to End

Study notes in the 13-step teaching format. Read these before an interview: each section answers a question you are likely to be asked.

---

## 1. The concept — "What problem does PodClass solve?"

A normal text-to-speech (TTS) reader is **passive**: it reads characters literally. Feed it `∇θ J(θ)` and it either skips it or says gibberish; feed it a dense definition and it reads it once and moves on.

PodClass is a **stateful, interactive AI audio tutor**:

- **Pedagogical transformation** — what the student *sees* (`display_text`: LaTeX, code, diagrams) is separated from what they *hear* (`spoken_text`: natural speech adapted to level, subject and language).
- **Segmented delivery** — an explanation is split into teaching segments: introduction → intuition/analogy → formal definition → equation walkthrough → worked example → recap.
- **Interruption & recovery** — every segment has a lesson ID and index, so the student can interrupt mid-sentence, ask a question about *that exact segment*, get an answer, and resume.

> **Interview one-liner:** "PodClass doesn't read notes aloud — it teaches them. It turns study material into a segmented, interruptible audio lesson where visuals and speech are generated separately."

## 2. The architecture — "How is the system split up?"

| Layer | Technology | Responsibility |
| :--- | :--- | :--- |
| Client | React + TypeScript (+ Capacitor for mobile) | Input (paste/upload/photo/mic), segment-aware audio queue, playback & interrupt controls |
| Core backend | Modern C++20 | API gateway, validation, rate limiting, secrets; Explanation Engine; Tutor State Machine; persistence |
| AI providers | Cloud LLM APIs / optional local model | Generating structured lessons, answers, podcast scripts |
| Speech engines | Local C++ TTS/STT, browser Web Speech fallback | Turning `spoken_text` into audio and voice questions into text |

**Why this split?** The UI is written once and runs on web, Android and iOS. All intelligence and secrets stay on the server, so a mobile app never contains an API key.

## 3. The workflow — "Walk me through what happens when a student uses it."

1. **Paste/upload → audio lesson** (Modules A, D, E): input → OCR if it's a photo (low-confidence regions flagged for correction) → backend builds a prompt-injection-safe prompt → LLM returns structured JSON segments → each segment synthesized and queued.
2. **Interrupt & tutor** (Modules B, F): during segment *k* the student interrupts → client stops audio and sends a cancel → backend attaches segment *k* + history to the question → answers → offers to resume at *k*.
3. **Podcast studio** (Module G): backend writes a 2–3 host script (Presenter, Expert, Curious Student) → student edits → each turn synthesized with its own voice → assembled into one episode.
4. **Long-form & library** (Modules H, I): long material chunked by topic and generated sequentially; position, bookmarks and transcripts saved locally and server-side so a refresh or device switch never loses the student's place.

## 4. The technology choices — "Why C++? Why React?"

- **C++20 backend** — fast HTTP serving, deterministic state handling, safe buffer management for audio, and direct integration with native C/C++ speech engines (no garbage-collection pauses, no FFI bridges).
- **TypeScript + React + Vite** — one strongly-typed UI for web/PWA, wrapped by Capacitor for Android/iOS.
- **Provider interfaces** (`ILLMProvider`, `ITTSEngine`, `ISTTEngine`) — abstract C++ base classes so we can swap a cloud API for a local engine without touching tutor logic. This is the *Dependency Inversion* principle.
- **Environment-isolated secrets** — keys live only in backend `.env`, which is git-ignored.

## 5–6. Files created

```text
PodClass/
├── README.md                     # product overview
├── PROJECT_STATUS.md             # milestone tracker
├── .gitignore                    # secrets, builds, model weights, audio
└── docs/learning/phase-0-task-1.md  # these notes
```

## 7. The important decisions inside README.md

1. **`display_text` vs `spoken_text`** — `\nabla_\theta J(\theta)` renders well on screen but is unspeakable. The LLM is asked for both: the equation *and* "the gradient of the cost function J with respect to theta".
2. **State machine, not just "pause"** — pausing an `<audio>` element tells the server nothing. A backend state machine knows which segment was playing, so a follow-up question has context and resume has a rollback point.
3. **Explicit platform boundaries** — Windows builds backend, web and Android; iOS needs macOS + Xcode. Stating this up front avoids surprises in Phase 10.

## 8–9. Running it (Windows PowerShell)

```powershell
git clone https://github.com/helloAi0/PodClass.git
Set-Location PodClass
Get-ChildItem
```

Expected: `README.md`, `PROJECT_STATUS.md`, `.gitignore`, `LICENSE`, `docs/`.

## 10. Common problems

- **UTF-8 BOM in PowerShell 5.1** — `Set-Content -Encoding UTF8` adds a 3-byte BOM that can break CMake and JSON parsers. Use `[System.IO.File]::WriteAllText(path, text, (New-Object System.Text.UTF8Encoding($false)))`.
- **Here-string terminator** — the closing `'@` must be at column 1, or PowerShell keeps reading input. Press Ctrl + C and re-paste.

## 11. Testing

```powershell
Test-Path .\README.md
Select-String -Path .\README.md -Pattern "## Core Product Philosophy|## Functional Modules|## System Overview|## Development Phases|## Security & Legal Baseline"
```

Expected: `True`, and five matching headings.

## 12. What comes next

Phase 0, Task 2 turns this model into a formal Mermaid architecture diagram (`ARCHITECTURE.md`): component boundaries, protocols (REST vs Server-Sent Events vs WebSockets), and deployment topologies (local prototype, cloud backend, mobile packaging).

## 13. Git workflow used

`.gitignore` was committed **before** any code, so `.env`, build output, `node_modules/` and multi-GB model files can never be committed by accident. Commit message follows Conventional Commits: `docs(phase-0): ...`.

---

### Likely interview questions from this task

- *Why separate display text from spoken text?* — Equations and code are visual; speech needs a natural paraphrase. Generating both avoids TTS reading symbols literally.
- *How does interruption work?* — Client stops playback and sends cancel; backend state machine knows the current segment, answers with it as context, and offers resume.
- *Why provider interfaces?* — Swap vendors or go offline without rewriting core logic; easier to unit-test with mock providers.
- *How do you keep API keys safe on mobile?* — You don't ship them. The app calls our backend; only the backend holds keys.
