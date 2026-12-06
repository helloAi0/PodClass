# Phase 2 Review and Sign-off

- **Phase:** 2 — C++20 Console Prototype
- **Review date:** 6 December 2026
- **Result:** ✅ **Complete, with open live-run items** (below). Phase 3 may start; the live items need *your* keys and PC.

Notes in → validated structured lesson → one audio file per segment, from a console, with no UI.

## 1. What Phase 2 produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | `ILLMProvider`, `IHttpClient`, Gemini adapter | [task-1](learning/phase-2-task-1.md) |
| 2 | HTTPS client, `.env` settings, `podclass-cli ask` | [task-2](learning/phase-2-task-2.md) |
| 3 | Lesson schema, Explanation Engine (validate + one repair) | [task-3](learning/phase-2-task-3.md) |
| 4 | OpenAI-compatible adapter (Groq/local), fallback chain | [task-4](learning/phase-2-task-4.md) |
| 5 | `ITTSEngine`, WAV writer, sherpa-onnx/Kokoro adapter | [task-5](learning/phase-2-task-5.md) |
| 6 | `manifest.json`, end-to-end CLI, benchmark harness, this review | [task-6](learning/phase-2-task-6.md) |

## 2. The pipeline today

```mermaid
flowchart LR
    N["notes.txt"] --> E["ExplanationEngine<br/>prompt · validate · 1 repair"]
    E --> C["FallbackLlmProvider<br/>Gemini → Groq → local"]
    E --> LES["Lesson"]
    LES --> A["render_lesson_audio"]
    A --> T["ITTSEngine<br/>Kokoro via sherpa-onnx"]
    T --> OUT["segment-NN-kind.wav<br/>manifest.json"]
    LES --> B["bench: success rate,<br/>attempts, latency"]
```

## 3. Acceptance criteria (PROJECT_PLAN.md, Phase 2)

| Criterion | Result | Evidence |
| :--- | :--- | :--- |
| Gradient-descent paragraph gives ≥ 4 segments with valid `display_text` / `spoken_text` | ⏳ **needs a live key** | The sample is in `samples/gradient-descent.txt`; the schema enforces 3–12 segments with an intro and a recap. Whether a real model gives ≥ 4 is exactly what `bench` measures. |
| LaTeX never in `spoken_text` | ✅ | `LessonValidator.RejectsLatexAndCodeInSpokenText`; the repair prompt names the exact problem |
| Each segment's audio plays in a standard player | ⏳ **partly** | Real Kokoro WAV produced and checked (mono, 24 kHz, non-silent) and the header is unit-tested field by field. **I could not listen**: please play one. |
| Malformed LLM JSON is repaired or gives a clear error, never a crash | ✅ | `InvalidAnswerIsRepairedOnce`, `GivesUpAfterOneRepair`, malformed-body tests; ASan/UBSan/TSan clean |
| API key only from environment; missing key gives a clear message | ✅ | `settings` tests; CLI exit 2 with instructions |
| CI green | ✅ | Windows MSVC 19.52 and Linux GCC 15.2 (see CHANGELOG / run history) |
| Writes `lesson.json` and an audio file per segment | ✅ (as `manifest.json`) | `lesson --audio` writes the lesson **plus** audio names and durations in one file |

## 4. Gates

| Gate | Status |
| :--- | :--- |
| G2 local GGUF model + licence | ❌ **still open**: no local model chosen; llama-server path is implemented but untested live. Kokoro's licence (Apache-2.0) was read. |
| G3 sherpa-onnx on MSVC; espeak-ng included? | ◐ Prebuilt for `win-x64-shared-MD-Release` exists; Linux build verified. espeak-ng is **ignored** by the v2.0 Kokoro path (lexicon used). Windows run and binary inspection pending. |
| G4 Gemini limits / Groq schema support | ◐ Groq confirmed from docs; Gemini per-model limits need the AI Studio console |
| G5 LLM benchmark | ◐ Harness ready (`podclass-cli bench`); **no results yet**. 10 passages × 3 languages still to be written. |

## 5. Honest list of what is NOT verified

1. No live call to Gemini or Groq has been made by me (sandbox network policy, no keys). Structured-output field names (`responseJsonSchema`) are unconfirmed.
2. Voice quality has not been heard by me.
3. The sherpa-onnx build on Windows has not been run.
4. `verify-env.ps1` has run on a CI Windows runner, not on your PC.
5. Hindi speech does not exist yet (Phase 6).

## 6. Your checklist (about 20 minutes)

1. `podclass-cli ask "..."` with your Gemini key; paste me any error.
2. `podclass-cli lesson backend\samples\gradient-descent.txt --audio out` (needs the speech build, Task 5 §8); play the WAVs.
3. `podclass-cli bench backend\samples\*.txt --runs 5 --json > bench.json` and send me the summary.

## 7. Risks carried into Phase 3

- Free-tier quota (R1): the fallback chain is built; real limits unmeasured.
- Latency: Kokoro ≈ 0.5× real time on CPU here, so streaming segment by segment is feasible; real numbers on your PC are needed.
- The 300 MB model must never enter Git (`.gitignore` covers `models/`; confirm before committing).

## 8. Tag

`v0.2.0` once you confirm the checklist in §6 (or tell me to tag now).
