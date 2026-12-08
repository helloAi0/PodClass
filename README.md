# PodClass

**AI-Powered Interactive Audio Tutor and Multilingual Learning Platform**

PodClass converts textbooks, lecture notes, photographs of handwritten or printed pages, and spoken questions into conversational, structured audio lessons. Unlike a passive text-to-speech screen reader, PodClass acts as an interactive university tutor — breaking complex concepts into intuitive analogies, step-by-step mathematical walkthroughs, worked numerical examples, and multi-host educational podcasts that students can interrupt at any moment.

---

## Project Status

**Phases 0 (design), 1 (toolchain), 2 (console prototype), 3 (HTTP backend) and 4 (web app) are complete.** The C++20 backend turns notes into a validated lesson (Gemini → Groq → local fallback) and into one WAV file per segment (offline Kokoro voice), and serves it over a REST + Server-Sent Events API with seekable audio, persistence and cancel (see [API_SPECIFICATION.md](API_SPECIFICATION.md)); 262 tests pass on Windows MSVC and Linux GCC in CI. The React web app (paste notes, watch parts appear, listen with seek and speed, resume after reload) has 129 unit and 7 browser tests. Next: Phase 5, the interactive tutor. Set up a Windows 11 machine with [docs/setup/windows-11.md](docs/setup/windows-11.md) and check it with `scripts/verify-env.ps1`. Live tracker: [PROJECT_STATUS.md](PROJECT_STATUS.md).

---

## Core Product Philosophy

1. **Teach, Do Not Merely Read:** Raw academic text is transformed into structured teaching segments that separate visual content (`display_text`, such as LaTeX equations and code) from natural spoken narration (`spoken_text`).
2. **Interruptible Conversation:** Students can pause or interrupt an explanation mid-sentence, ask follow-up questions by text or voice, request simpler analogies or deeper mathematical proofs, and resume right where they left off.
3. **C++-Centred Core Architecture:** Core orchestration, AI provider integration, speech/audio pipelines, security validation, and persistence are engineered in **Modern C++20**, paired with a reusable **React + TypeScript** frontend for Web, PWA, Android, and iOS.
4. **Free-First & Verifiable:** Built prioritising open-source tools, offline-capable local inference where practical, and free-tier APIs — with explicit licence tracking and zero unverified claims.

---

## Functional Modules

| Module | Name | Capability Summary |
| :--- | :--- | :--- |
| **A** | **Paste-and-Listen Explainer** | Converts pasted text or uploaded notes into level- and style-adapted spoken lessons. |
| **B** | **Interactive AI Tutor** | Supports mid-lesson interruption, context-aware Q&A, simplification, formulas, numericals, and quizzes. |
| **C** | **Synthetic Voice Library** | Original synthetic teacher personas with configurable speed, tone, and language (no celebrity cloning). |
| **D** | **Multilingual Learning** | Independent input, explanation, and voice languages (starting with English & Hindi/Hinglish; expanding after quality verification). |
| **E** | **Photo-to-Notes** | Extracts text from printed/handwritten note photos and exposes uncertain OCR/math regions for user correction. |
| **F** | **Voice Input & STT** | Records spoken questions via microphone, displays editable transcripts, and responds aloud. |
| **G** | **Podcast Generator** | Generates 2-host and 3-host conversational episodes with editable scripts and independent speaker voices. |
| **H** | **Long-Form Listening** | Topic-aware chunking and incremental audio queuing for 20+ minute sessions with crash/refresh recovery. |
| **I** | **Lesson Library** | Relational persistence for saved lessons, transcripts, podcasts, bookmarks, and playback progress. |

---

## System Overview

```text
[ Student: Web / PWA / Android / iOS (React + TypeScript) ]
                         │
                         ▼  REST / Streaming (JSON + Audio)
[ Core Application Server (Modern C++20) ]
   ├── API & Security Layer (Validation, Rate Limiting, Secret Isolation)
   ├── Explanation Engine (Structured JSON Lesson Segmentation)
   ├── Interactive Tutor State Machine (Context & Cancellation)
   ├── Storage Layer (SQLite -> PostgreSQL migration path)
   └── Provider Abstractions:
         ├── ILLMProvider  ──► Cloud Free-Tier APIs / Optional Local LLM
         ├── ITTSEngine    ──► Local C++ TTS / Browser Web Speech Fallback
         ├── ISTTEngine    ──► Local C++ STT / Browser Speech Recognition
         └── IOCREngine    ──► Local OCR / Cloud Vision (Photo-to-Notes)
```

### How a lesson flows (end to end)

1. **Input** — the student pastes text, uploads a file, records a question, or photographs notes.
2. **Extract & verify** — images go through OCR; low-confidence math/handwriting is flagged for the student to fix.
3. **Structure** — the C++ backend wraps the verified text in a prompt-injection-safe teaching prompt and asks the LLM for a structured JSON lesson (intro → intuition → definition → equation walkthrough → worked example → recap), each segment with `display_text` and `spoken_text`.
4. **Synthesize & play** — each segment's `spoken_text` is turned into audio with the chosen synthetic persona voice and queued in the client player.
5. **Interrupt & resume** — while segment *k* plays, the student interrupts; the client stops audio and cancels in-flight generation, the backend answers using segment *k* as context, then offers to resume from *k*.

---

## Documentation

| Document | What it answers |
| :--- | :--- |
| [ARCHITECTURE.md](ARCHITECTURE.md) | How the parts fit together: components, protocols, flows, state machine, data model, deployment |
| [PROJECT_PLAN.md](PROJECT_PLAN.md) | What gets built when, and how each phase is proven done |
| [TECHNOLOGY_COMPARISON.md](TECHNOLOGY_COMPARISON.md) | Which AI, speech and OCR engines, and why |
| [TECH_STACK.md](TECH_STACK.md) | Which C++ and frontend libraries, versions and build tools |
| [SECURITY_AND_PRIVACY.md](SECURITY_AND_PRIVACY.md) | Threat model, upload rules, auth, privacy and data-protection mapping |
| [LICENCE_INVENTORY.md](LICENCE_INVENTORY.md) | Every dependency's licence and our obligations |
| [docs/PHASE_0_REVIEW.md](docs/PHASE_0_REVIEW.md) | Phase 0 sign-off: decisions, checks, open gates |
| [docs/PHASE_1_REVIEW.md](docs/PHASE_1_REVIEW.md) | Phase 1 sign-off: toolchain, backend skeleton, CI |
| [docs/adr/](docs/adr/) | Architecture Decision Records 0001–0006 |
| [docs/learning/](docs/learning/) | Study notes for every task, with interview questions |
| [docs/setup/windows-11.md](docs/setup/windows-11.md) | Installing the toolchain on Windows 11 |
| [CHANGELOG.md](CHANGELOG.md) | What changed, phase by phase |

**Key decisions at a glance**

| Area | Choice |
| :--- | :--- |
| LLM | Gemini free tier → Groq fallback → llama.cpp offline ([ADR 0001](docs/adr/0001-llm-provider-strategy.md)) |
| Text-to-speech | sherpa-onnx with Kokoro (English) / Piper (Hindi) voices; Gemini TTS optional ([ADR 0002](docs/adr/0002-tts-engine-strategy.md)) |
| Speech-to-text | Groq Whisper → local Whisper via sherpa-onnx, Silero VAD ([ADR 0003](docs/adr/0003-stt-engine-strategy.md)) |
| Photo-to-Notes | Gemini vision + Tesseract 5 cross-check, student review ([ADR 0004](docs/adr/0004-ocr-strategy.md)) |
| HTTP | cpp-httplib: REST + Server-Sent Events + HTTPS client ([ADR 0005](docs/adr/0005-http-library.md)) |
| Auth | Localhost-only locally; Argon2id + HttpOnly cookies when hosted ([ADR 0006](docs/adr/0006-authentication.md)) |

---

## Repository Structure

```text
PodClass/
├── README.md                    # Project overview and product model
├── PROJECT_PLAN.md              # Phased roadmap and acceptance criteria
├── PROJECT_STATUS.md            # Live engineering milestone tracker
├── ARCHITECTURE.md              # Detailed diagrams and data-flow contracts
├── TECH_STACK.md                # Verified libraries, versions, and build setup
├── TECHNOLOGY_COMPARISON.md     # Benchmarks and trade-offs for LLM/TTS/STT/OCR
├── SECURITY_AND_PRIVACY.md      # Threat model, upload validation, and data handling
├── LICENCE_INVENTORY.md         # Verified software, model, and asset licences
├── API_SPECIFICATION.md         # Backend HTTP/streaming endpoint contracts (Phase 3, done)
├── CHANGELOG.md                 # Versioned release notes
├── LICENSE                      # MIT
├── .gitignore                   # Excludes secrets (.env), build artifacts, and model weights
├── docs/                        # Architecture, setup guides, ADRs, learning notes, test logs
├── backend/                     # Modern C++20 CMake project, tests, and third-party deps
├── frontend/                    # React + TypeScript + Vite web/PWA client
├── mobile/                      # Capacitor configuration, Android project, and iOS build docs
├── models/                      # Model manifest examples and download/licence instructions
├── scripts/                     # Developer automation and verification scripts
└── .github/workflows/           # CI pipelines
```

Files marked with a phase are created when that phase is reached; see [PROJECT_STATUS.md](PROJECT_STATUS.md) for what exists today.

---

## Development Phases

| Phase | Scope |
| :--- | :--- |
| **0** | Research, Feasibility, and System Design ✅ *complete* |
| **1** | Windows 11 Development Environment (MSVC, CMake, Git, Node.js) & C++ Fundamentals ✅ *complete* |
| **2** | C++20 Console Prototype (LLM Explanation + C++ TTS Audio Output) *(next)* |
| **3** | C++20 HTTP Backend & REST/Streaming API |
| **4** | React + TypeScript Web Application & Audio Player |
| **5** | Real-Time Interactive AI Tutor & Interruption Handling |
| **6** | Multilingual Explanations & Original Synthetic Voice Personas |
| **7** | Photo-to-Notes (OCR) & Voice Input (Speech-to-Text) |
| **8** | Multi-Host Podcast Generation Studio |
| **9** | Long-Form Listening (20+ Minutes) & Lesson Library Persistence |
| **10** | Progressive Web App (PWA), Android, & iOS Build Configuration |
| **11** | Comprehensive Functional, Edge-Case, & Security Testing |

---

## Security & Legal Baseline

- **Zero Client Secrets:** All third-party API keys remain strictly on the C++ backend via environment variables.
- **Untrusted Input Handling:** Uploaded documents and images are validated by content, size, and sanitized filenames, and treated strictly as data — never as system instructions.
- **Ethical Voice Policy:** Only original synthetic voices and consented voice datasets are used. Real-person voice cloning without documented consent is prohibited.
- **Platform Honesty:** Development targets Windows 11 (MSVC + PowerShell). Android builds can be compiled on Windows; native iOS builds and App Store releases require macOS and Xcode.

---

## Licence

PodClass source code is released under the [MIT License](LICENSE). Third-party models, voices, and libraries carry their own licences, tracked in [LICENCE_INVENTORY.md](LICENCE_INVENTORY.md).
