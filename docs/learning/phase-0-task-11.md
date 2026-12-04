# Phase 0, Task 11 — Phase 0 Review (and the Whole of Phase 0 in One Page)

Study notes in the 13-step teaching format. **This is the page to revise from before an interview**, because it summarises all of Phase 0.

---

## 1. The concept — "Why review a phase before moving on?"

A review is a **gate**. Before writing code, we check that every decision is actually made, the documents agree with each other, every "done" criterion passes, and the remaining unknowns are written down with a deadline. Skipping this means discovering contradictions halfway through coding, when they're expensive to fix.

## 2. The architecture — PodClass in 60 seconds

> PodClass turns notes, photos and spoken questions into **interruptible spoken lessons**. A **React + TypeScript** app talks to a **C++20 backend** over REST, with lesson segments streamed back using **Server-Sent Events**. The backend asks an LLM for a **structured JSON lesson** in which every segment has `display_text` (what you see, e.g. LaTeX) and `spoken_text` (what you hear), then turns each segment into audio. A **tutor state machine** tracks which segment is playing, so a student can interrupt, ask a question about that exact segment, and resume. Every AI capability (LLM, text-to-speech, speech-to-text, OCR) sits behind a **C++ interface**, with a free cloud service by default and a local engine for Private mode.

## 3. The workflow — the four main flows

1. **Paste → listen:** text → LLM JSON segments → TTS per segment → SSE `segment.ready` → audio plays while later segments still generate.
2. **Interrupt → ask → resume:** the client pauses instantly → backend cancels in-flight work → answers with segment *k* as context → resumes at the stored position.
3. **Photo → notes:** upload checks → Gemini vision + Tesseract cross-check → highlighted regions → student confirms → flow 1.
4. **Podcast:** 2–3 host script → student edits → per-host voices → one episode.

## 4. Every technology decision, with its one-line reason

| Area | Choice | One-line reason |
| :--- | :--- | :--- |
| LLM | Gemini free → Groq → llama.cpp | Best free multilingual quality, a fast fallback with no retention, and an offline option |
| TTS | sherpa-onnx + Kokoro / Piper | One Apache-2.0 C++ runtime; many English voices; a dedicated Hindi voice |
| STT | Groq Whisper → local Whisper, Silero VAD | Best free accuracy; offline path reuses sherpa-onnx |
| OCR | Gemini vision + Tesseract cross-check | Handwriting, Hindi and maths online; engine disagreement flags errors honestly |
| HTTP | cpp-httplib | One header: REST + SSE + HTTPS client, with official LLM-streaming examples |
| Data | nlohmann/json + schema validator, SQLiteCpp | Readable; validate every LLM response; zero-setup database |
| Build | CMake + Ninja + vcpkg (MSVC, C++20) | Reproducible Windows builds with pinned versions |
| Frontend | React 19.3, TypeScript 7, Vite 8, KaTeX | Typed UI, fast tooling, client-side maths rendering |
| Mobile | Capacitor 8 | Same web build becomes Android/iOS apps |
| Auth | Localhost-only locally; Argon2id + HttpOnly cookies hosted | Simplest safe option at each scale |

## 5–6. Files created in this task

```text
docs/PHASE_0_REVIEW.md            # sign-off: deliverables, checks, consistency, gates, risks
CHANGELOG.md                      # Phase 0 entry
docs/learning/phase-0-task-11.md  # this page
```

`README.md` gained Project Status, Documentation and Key-decisions sections, and `PROJECT_PLAN.md` has all Phase 0 criteria ticked.

## 7. Important ideas explained

- **"Done with notes" is honest.** Three criteria pass with explicit exceptions (versions pinned later, two decisions scheduled for Phase 3, two licences gated). Hiding them would be worse than stating them.
- **Gates (G1–G8)** turn unknowns into dated tasks: e.g. "read the Hindi voice licence before Phase 6".
- **The repeated pattern.** Cloud for quality, local for privacy, and an interface in between. If you can explain this one idea, you can explain most of the design.
- **Risks that became real.** Two "free" LLM providers had dropped free API access: evidence that the fallback design was the right call.

## 8–9. Running it

The automated review checks were: render all 20 Mermaid diagrams, parse all JSON examples, resolve every link and anchor between documents, scan for secrets, and verify 35 licence files. All passed.

## 10. Common problems a review catches

- Labels that went out of date ("(Phase 0)", "current") → fixed in the README.
- Plans that still say "chosen later" after the choice is made → Phase 1 now names vcpkg.
- Broken links after files are renamed → link checker.

## 11. Testing

See [PHASE_0_REVIEW.md §4](../PHASE_0_REVIEW.md#4-automated-checks-run-for-this-review): 20/20 diagrams, 4/4 JSON, all links, 35/35 licences, 0 secrets.

## 12. What comes next

**Phase 1:** set up the Windows 11 toolchain (MSVC, CMake, Ninja, Git, vcpkg, Node.js), write `scripts/verify-env.ps1`, create the `backend/` CMake + vcpkg skeleton with one passing GoogleTest, and cover the C++ fundamentals we'll rely on (RAII, smart pointers, `string_view`, move semantics, `jthread`/`stop_token`).

## 13. Git workflow

Commit: `docs(phase-0): complete Phase 0 review, changelog and README documentation index`, pushed to `main`.

---

### Interview questions covering all of Phase 0

1. *Describe your project in one minute.* → §2 above.
2. *What's the hardest technical problem?* → Interruption: instant local pause, server-side cancellation tokens, and a persisted state machine so resume is exact.
3. *Why C++ for the backend?* → Direct integration with native speech engines (sherpa-onnx, Tesseract, llama.cpp), predictable performance, no garbage-collection pauses, and it was a learning goal.
4. *Why SSE over WebSockets?* → One-way streaming over plain HTTP with auto-reconnect; WebSockets are reserved for future live voice.
5. *How do you make LLM output reliable?* → Schema-constrained JSON, strict validation, one repair attempt, fallback provider.
6. *How do you handle privacy?* → Notices, Private mode with local engines, deleting photos and audio after use, and a DPDP Rules mapping.
7. *What did research change?* → Mistral and Cerebras were rejected (no free API); the espeak-ng GPL was found; Surya was rejected on its weights licence.
8. *What would you do differently at scale?* → Async HTTP (Drogon), PostgreSQL, object storage, paid provider tiers. The interfaces make each one a contained change.
