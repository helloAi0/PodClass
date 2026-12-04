# Phase 0 Review and Sign-off

- **Phase:** 0 — Research, Feasibility, and System Design
- **Review date:** 4 December 2026
- **Result:** ✅ **Complete.** Phase 1 may start.

Phase 0 decided *what* to build and *with what*, using verified sources, before writing any application code. This review checks that the decisions are complete, consistent and honest about what is still unknown.

---

## 1. What Phase 0 Produced

| Task | Deliverable | Decision record |
| :--- | :--- | :--- |
| 1 | [README.md](../README.md): product overview, Modules A–I | — |
| 2 | [ARCHITECTURE.md](../ARCHITECTURE.md): components, protocols, flows, state machine, data model, deployment | — |
| 3 | [PROJECT_PLAN.md](../PROJECT_PLAN.md): phases, acceptance criteria, metrics, risks | — |
| 4 | [TECHNOLOGY_COMPARISON.md §1](../TECHNOLOGY_COMPARISON.md#1-large-language-models-llm): LLM providers | [ADR 0001](adr/0001-llm-provider-strategy.md) |
| 5 | [§2](../TECHNOLOGY_COMPARISON.md#2-text-to-speech-tts): Text-to-speech | [ADR 0002](adr/0002-tts-engine-strategy.md) |
| 6 | [§3](../TECHNOLOGY_COMPARISON.md#3-speech-to-text-stt): Speech-to-text | [ADR 0003](adr/0003-stt-engine-strategy.md) |
| 7 | [§4](../TECHNOLOGY_COMPARISON.md#4-ocr--handwriting--math-recognition): OCR, handwriting, maths | [ADR 0004](adr/0004-ocr-strategy.md) |
| 8 | [TECH_STACK.md](../TECH_STACK.md): libraries, versions, build | [ADR 0005](adr/0005-http-library.md) |
| 9 | [SECURITY_AND_PRIVACY.md](../SECURITY_AND_PRIVACY.md): threat model, privacy, auth | [ADR 0006](adr/0006-authentication.md) |
| 10 | [LICENCE_INVENTORY.md](../LICENCE_INVENTORY.md): licences and obligations | — |
| 11 | This review | — |

Study notes for every task: [docs/learning/](learning/).

---

## 2. Final Architecture in One Picture

```mermaid
flowchart TB
    subgraph Client["React 19.3 + TypeScript 7 (Web / PWA / Capacitor 8)"]
        UI["Lesson UI · KaTeX · audio queue · mic · camera"]
    end
    subgraph Server["C++20 backend — cpp-httplib (REST + SSE)"]
        Core["Explanation Engine · Tutor State Machine · Podcast Studio · Long-Form Planner<br/>Job Scheduler with cancellation · SQLiteCpp"]
        subgraph Ifaces["Provider interfaces"]
            LLM["ILLMProvider"]
            TTS["ITTSEngine"]
            STT["ISTTEngine"]
            OCR["IOCREngine"]
        end
    end
    subgraph Online["Free cloud (default)"]
        Gem["Gemini API<br/>lessons · vision OCR · optional TTS"]
        Groq["Groq<br/>fallback LLM · Whisper STT"]
    end
    subgraph Offline["Local (Private mode)"]
        Llama["llama.cpp"]
        Sherpa["sherpa-onnx<br/>Kokoro/Piper TTS · Whisper STT · Silero VAD"]
        Tess["Tesseract 5"]
    end
    UI -- "REST · SSE · audio GET" --> Core
    Core --> LLM & TTS & STT & OCR
    LLM --> Gem & Groq & Llama
    TTS --> Sherpa
    TTS -.-> Gem
    STT --> Groq & Sherpa
    OCR --> Gem & Tess
```

**The pattern repeated in every area:** a free cloud service for quality, a local engine for privacy and offline use, and one C++ interface so either can be swapped without touching tutor logic.

---

## 3. Acceptance Criteria (PROJECT_PLAN.md, Phase 0)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| Every Phase 0 document exists and is linked from `README.md` | ✅ | README "Documentation" table links all 7 documents, the ADRs and the study notes |
| Each chosen library/engine/provider has version, official source, licence, Windows note | ✅ with note | TECH_STACK.md §2–§4, TECHNOLOGY_COMPARISON.md, LICENCE_INVENTORY.md. sherpa-onnx, Tesseract and the local GGUF model are version-pinned in the phase that first uses them |
| At least one free option for LLM, TTS, STT and OCR | ✅ | ADRs 0001–0004: every area has a free cloud **and** a free local option |
| Every row of ARCHITECTURE.md §12 has a decision and a reason | ✅ with note | 8 rows decided; audio codec (WAV now, compressed format in a Phase 3 spike) and exact REST paths (Phase 3 `API_SPECIFICATION.md`) deliberately scheduled |
| No chosen model or voice has a licence forbidding intended use | ✅ with gates | All approved items permissive; Piper Hindi voice and local GGUF model are **blocked until read** |

---

## 4. Automated Checks Run for This Review

| Check | Result |
| :--- | :--- |
| Markdown files scanned | 27 (including this review) |
| Mermaid diagrams rendered with Mermaid CLI | 20 / 20 render |
| JSON examples parsed | 4 / 4 valid |
| Relative links and `#anchors` between documents | All resolve |
| Reference-style link definitions | All defined |
| Licence files fetched from official GitHub repos and identified | 35 / 35 match |
| Secret patterns (API keys, tokens) in repository | None found |
| Stale markers ("Listen & Learn", "(Phase 0)" placeholders, "Not started") | 3 README labels found and fixed |

---

## 5. Consistency Review

| Question | Finding |
| :--- | :--- |
| Do README, ARCHITECTURE and the ADRs list the same four provider interfaces? | ✅ `ILLMProvider`, `ITTSEngine`, `ISTTEngine`, `IOCREngine` everywhere |
| Does the OCR contract match the architecture? | ✅ ARCHITECTURE.md §3 `OcrPage` is refined (not contradicted) by the OCR JSON contract in TECHNOLOGY_COMPARISON.md §4.4 |
| Do privacy rules match provider facts? | ✅ SECURITY_AND_PRIVACY.md §8.2 uses the same data-use findings as ADRs 0001–0004 |
| Is the GPL finding handled consistently? | ✅ ADR 0002, TECH_STACK.md and LICENCE_INVENTORY.md §7 agree: server-side only; on-device TTS needs review |
| Does the plan reflect decisions made later? | ✅ Phase 1 now names vcpkg; Phase 0 task table fully ticked |

---

## 6. Open Gates Carried Forward

These are known unknowns, each with the phase that must clear it.

| # | Gate | Must be cleared in |
| :--- | :--- | :--- |
| G1 | Pin the vcpkg baseline; confirm vcpkg port names/features; confirm SQLite, CMake, Node.js, MSVC terms | Phase 1 |
| G2 | Choose the local GGUF model for Private mode **and read its licence** before download | Phase 2 |
| G3 | sherpa-onnx integration spike on MSVC: prebuilt vs build; confirm whether espeak-ng is included | Phase 2 |
| G4 | Record Gemini per-model free limits from the AI Studio console; verify Groq JSON-schema support per model | Phase 2 |
| G5 | Run the LLM benchmark (10 passages × English/Hindi/Hinglish) | Phase 2 |
| G6 | Choose the compressed audio format after browser and mobile playback tests | Phase 3 |
| G7 | Read the Piper Hindi voice `MODEL_CARD`; run the TTS listening test | Phase 6 (licence read before first download) |
| G8 | STT and OCR benchmarks | Phase 7 |

---

## 7. Risk Register Update

| Risk | Change since PROJECT_PLAN.md | Status |
| :--- | :--- | :--- |
| R1 Free LLM tiers change | Confirmed real: Mistral and Cerebras dropped permanent free API access | Mitigated: fallback chain + local mode |
| R2 Poor Hindi TTS | Confirmed: Kokoro authors grade Hindi "C" | Mitigated: Piper Hindi, Gemini TTS option, listening test |
| R4 C++ library lacks SSE | Resolved: cpp-httplib has official SSE support | Closed |
| R5 Licence forbids use | Found espeak-ng GPL-3.0 and Surya weights threshold | Mitigated: server-side only; Surya rejected |
| R6 Prompt injection | Designed for: layered defences, model has no tools | Mitigated (tested in Phase 11) |
| R8 Scope too large | Unchanged | MVP line after Phase 5 |

---

## 8. Ready for Phase 1

Phase 1 needs, on the developer's **Windows 11** PC:

1. Visual Studio Build Tools with "Desktop development with C++" (MSVC, C++20)
2. CMake (4.x) and Ninja (bundled with Visual Studio)
3. Git
4. vcpkg, cloned and with `VCPKG_ROOT` set
5. Node.js LTS (≥ 22)
6. VS Code with the C/C++ and CMake Tools extensions

Phase 1 deliverables (PROJECT_PLAN.md): `docs/setup/windows-11.md`, `scripts/verify-env.ps1`, the `backend/` CMake + vcpkg skeleton with one passing GoogleTest, and C++ fundamentals notes.

**Sign-off:** Phase 0 complete — 4 December 2026.
