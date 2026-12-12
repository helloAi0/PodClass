# Phase 8 Review and Sign-off

- **Phase:** 8 — Multi-Host Podcast Generation Studio (Module G)
- **Review date:** 12 December 2026
- **Result:** ⚠️ **Built and tested; two acceptance items are only partly proven** (length after recalibration is not re-measured; "distinct voices" has pitch evidence but no human listener). No real model has written a script yet. Phase 9 may start.

## 1. What Phase 8 produced
| Task | Deliverable | Study notes |
| :--- | :--- | :--- |
| 1 | Podcast domain (presenter / expert / student), script validator, host voice assignment, new voice `en-eli` | [task-1](learning/phase-8-task-1.md) |
| 2 | Script prompt and engine: word budget, no-filler rule, notes treated as data, one repair attempt | [task-2](learning/phase-8-task-2.md) |
| 3 | Storage (migration v4), `PodcastService`, create/read/list/edit/voices/cancel/delete endpoints | [task-3](learning/phase-8-task-3.md) |
| 4 | Voicing: per-host voices, 400 ms pauses, one episode WAV, `podcast.turn.ready` events, reuse of unchanged turns | [task-4](learning/phase-8-task-4.md) |
| 5 | Web studio: create, edit script, choose voices, progress, player with speaker highlight, download | [task-5](learning/phase-8-task-5.md) |
| 6 | Acceptance runs with real voices; words-per-minute 180 → 200 ([results](podcast-sample/RESULTS.md)) | [task-6](learning/phase-8-task-6.md) |

## 2. Test evidence
Backend 475 unit + 26 integration under ASan/UBSan; frontend 221 unit; 16 Playwright tests (mock backend, Chromium, axe scans, 360 px); bundle check clean. Real-server runs with real Kokoro and Whisper: six episodes (2 and 3 hosts, 1–10 min), an edit test, and the web journey against the real C++ server. **The model in every run was a fake returning fixed or hand-written scripts.**

## 3. Acceptance criteria
| Criterion | Result | Evidence and limit |
| :--- | :--- | :--- |
| 2-host and 3-host episodes generate with distinct voices per speaker | ⚠️ **partly** | Both episode types rendered; the server refuses two hosts sharing a voice; measured pitch 209 / 164 / 128 Hz (presenter / student / expert). **No human listened**; student and expert are the closest pair. "Generate" used scripted text, not a real model. English only. |
| Edits to the script appear in the rendered audio | ✅ (English) | Edited one turn: only that turn was re-voiced, the episode changed, Whisper heard the new words. |
| Episode downloads and plays in a standard player; length within ±10 % of target | ⚠️ **partly** | Downloads and plays through the browser's own `<audio>` in Chromium (not Safari/Firefox/phone). At 180 wpm, 2 of 6 episodes were over 10 % short (0.873, 0.905 borderline); pace measured 197–206 wpm, constant now 200. The new fit (about 0.97–1.02) is **calculated, not re-measured**, on hand-written English scripts; a real model's length accuracy is unknown (the engine flags scripts outside 75–125 % and refuses above 150 %). |
| Turns stream to the UI as they render (`podcast.turn.ready`) | ✅ (with limit) | Events arrive from about 3 s on while later turns are voiced; the web page itself polls once a second rather than consuming the event stream. |

## 4. Open items carried forward
1. **Real-LLM run** with your Gemini key: script quality (repetition, shallowness, role fit), length accuracy, and re-check of ±10 % at 200 wpm.
2. **Human listening** to confirm the three English voices are easy to tell apart (consider a different expert/student pair if not).
3. **Hindi podcasts** (hi-asha, hi-meera, hi-ravi, hi-kabir) were never rendered or measured; **Hinglish podcasts** are deferred.
4. The web page polls; it does not use the SSE stream. Fine for now; a Phase 9/10 improvement.
5. Episodes are one WAV (about 3 MB/min); no MP3/AAC download yet. Max 40 minutes.
6. No background music, intro/outro, or per-turn pacing control.
7. Podcasts and audio files have no age-based cleanup; no authentication until Phase 10 (keep on loopback).
8. Not tested: Windows build of the podcast code, Safari/Firefox, phones; CI for commits since 12e3859 (repository moved to `tahaudaipurwala/PodClass`).
9. From earlier phases: Phase 6 live-LLM and native-speaker items, Phase 7 real OCR run, tags v0.2.0–v0.4.0, Gate G2.
