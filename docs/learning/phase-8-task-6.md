# Phase 8, Task 6 — Acceptance runs and length calibration

## 1. Concept
A feature is not done because its tests pass. Task 6 checks the Phase 8 acceptance criteria on the real server with real voices, and fixes the one number that was only a guess: how many words fit in a minute.

## 2. Architecture
No new product code. A stdlib-only tool `docs/podcast-sample/measure_podcast.py` drives the public HTTP API (create, render, SSE events, download, edit) and measures. `sample_scripts.py` builds valid scripts of any size from fixed sentence banks so a fake model can return them.

## 3. Workflow
Start the real server (Kokoro + Whisper, fake LLM) -> for each case create a podcast with a script of `minutes x wpm` words -> render -> record turn-event times, episode length, voice pitch per role, speech-to-text error rate -> edit one turn, re-render, check what changed.

## 4. Technology
Python standard library (+ optional numpy for pitch), ffmpeg for decoding, the server's own `/api/v1/stt`.

## 5. Files
`docs/podcast-sample/measure_podcast.py`, `sample_scripts.py`, `RESULTS.md`; constant `kPodcastWordsPerMinute` in `backend/src/services/podcast_engine.hpp`; expectations in `podcast_engine_test.cpp`.

## 6. Complete code
See the files above. The only product change: `kPodcastWordsPerMinute = 200` (was 180).

## 7. Important code explained
Episode length is `words / wpm` plus pauses. Measuring `wpm with pauses` (episode seconds, not speech seconds) is what matters for "length within +-10% of target", because listeners hear the pauses too.

## 8. Run
```
measure_podcast.py --base http://127.0.0.1:8080 --cases 2:1,3:1,3:3,2:5,3:5,3:10 --stt
```
(needs a server with TTS and STT models; the LLM can be real or a fake serving `--fake-script-file`).

## 9. Expected output / results
Table in `docs/podcast-sample/RESULTS.md`. Pace measured 197-206 wpm with pauses; voicing 2.3-2.6x faster than realtime; turn events stream (first at ~3 s); three distinct pitches (209 / 164 / 128 Hz); STT error 5.6-6.3%; the edit test re-voiced only the edited turn.

## 10. Debug common problems
- Episode too short/long -> recalibrate the constant from a measurement, not a guess.
- 429 while fetching many turn files -> the gateway allows 5 requests/s per IP; wait for Retry-After.
- WAV from an ffmpeg pipe has unknown length -> write to a temp file first.

## 11. Test
475 unit + 26 integration tests pass (ASan/UBSan) with the new constant.

## 12. Connection to next module
Task 7 reviews Phase 8 against its criteria. Phase 9 (long-form listening and library) will reuse episodes as library items.

## 13. GitHub workflow
Commit "Phase 8 Task 6: acceptance runs and length calibration" to `main`.

## Honest limits
- Scripts were hand-written, not model-written; a real model's wording and length accuracy are untested (no Gemini key here).
- With 200 wpm the +-10% result is computed from the measurements, not re-measured.
- English only; Hindi podcasts not run.
- "Voices are distinct" is shown by pitch only; it needs human listening.
- Not run on Windows, phones or other browsers.
