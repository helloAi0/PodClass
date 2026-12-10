# Phase 6 Review and Sign-off

- **Phase:** 6 — Multilingual Explanations & Synthetic Voice Personas (Modules C and D)
- **Review date:** 10 December 2026
- **Result:** ⚠️ **Built and tested; not fully accepted.** Two acceptance items are open because they need a real model or a human listener (§3). Phase 7 may start; the open items carry forward.

## 1. What Phase 6 produced

| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | Voice library of six original personas, `GET /api/v1/voices`, licence rows enforced by a test, ADR 0007 | [task-1](learning/phase-6-task-1.md) |
| 2 | Hindi speech: Kokoro v1.0 multi-language + espeak-ng as a separate program (GPL kept out of our binary) | [task-2](learning/phase-6-task-2.md) |
| 3 | Voice stored per lesson (schema v3), validated, used by lessons and tutor answers; preview endpoint | [task-3](learning/phase-6-task-3.md) |
| 4 | Hindi/Hinglish prompt rules, script-of-letters check, one repair attempt, text-only wrong-script answers | [task-4](learning/phase-6-task-4.md) |
| 5 | Web language/voice picker with sample playback, remembered choices | [task-5](learning/phase-6-task-5.md) |
| 6 | Fixed 5-lesson Hindi sample, scripts, rating protocol | [task-6](learning/phase-6-task-6.md) |

## 2. Test evidence
Backend 388 tests (362 unit + 26 integration) under ASan/UBSan; frontend 159 unit tests; 9 Playwright tests (mock backend, Chromium) including layout and axe scans; bundle check clean. Real-server runs with a **fake LLM**: English and Hindi lessons produced non-silent 24 kHz audio; all six voices reported available; old database migrated to v3; wrong-language voice rejected with 400.

## 3. Acceptance criteria (PROJECT_PLAN.md, Phase 6)

| Criterion | Result | Evidence and limit |
| :--- | :--- | :--- |
| English notes → Hindi explanation, spoken by a Hindi voice | ⚠️ **half** | Pipeline proven end to end with a scripted LLM that returns a Hindi lesson. **Not verified:** a real LLM writing the Hindi lesson. |
| Hinglish mode gives Roman-script Hindi with English technical terms | ⚠️ **half** | Display/spoken two-script design and checker thresholds are tested on written samples. Not verified with a live model. |
| Every voice has a licence entry permitting this use | ✅ | `voice_test` reads `LICENCE_INVENTORY.md` and fails if a voice lacks a row. Kokoro: Apache-2.0. |
| No voice imitates a real person | ✅ | Six original personas from a generic multi-speaker model; no cloning path exists in the code. Speaker ids are model presets, not named people. |
| Native speaker rates the 5-lesson sample understandable | ❌ **open** | Sample, scripts and protocol exist ([hindi-sample](hindi-sample/RATING_PROTOCOL.md)). **No audio was generated for rating and nobody has listened.** Kokoro's authors grade Hindi "C", so failure is plausible. |

## 4. Open items carried forward
1. Live LLM run for English→Hindi and Hinglish (needs your key).
2. Native-speaker rating (pass rule: 4 of 5 lessons understandable).
3. Windows run of the espeak-ng path (`_popen`) — compiled by CI only; user setup needs the ~350 MB 54-voice Kokoro package and espeak-ng.
4. CI results for commits 12e3859, 79e3da9, 4b9b570, c836a5d unseen; the repository moved to `tahaudaipurwala/PodClass`, so my lookups failed.
5. First answer sound takes ~8 s on this CPU (whole answer voiced before play).
6. Chromium only; no authentication until Phase 10 (keep the server on loopback).
7. Tags v0.2.0–v0.4.0 and Gate G2 await your decision.
