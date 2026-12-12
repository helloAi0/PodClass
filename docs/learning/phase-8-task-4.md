# Phase 8, Task 4 — Voicing the episode

## 1. Concept
The script becomes sound in three moves: voice each turn with its host's voice, put a short pause between speakers, join everything into one file. Each turn is also kept on its own, so the app can highlight the current speaker and so an edit re-voices only what changed.

## 2. Architecture
`PodcastService::render` -> separate single-worker job queue (voicing is slow; script writing stays responsive) -> `ITTSEngine` per turn -> `AudioStore` (content-hash files) -> `audio::EpisodeBuilder` -> episode file. Progress goes through the existing `EventHub` and Server-Sent Events.

## 3. Workflow
render -> `begin_render` (Ready script, not already voicing) -> for each turn: reuse stored audio if the turn is unchanged, else synthesize, store, record -> `podcast.turn.ready` -> join with 400 ms pauses -> store episode -> `render_status = done` -> `podcast.rendered`.

## 4. Technology
Kokoro (sherpa-onnx) through the existing TTS interface; 16-bit PCM WAV; SQLite migration v5.

## 5. Files
`audio/episode.{hpp,cpp}` (WAV parse, encode, `EpisodeBuilder`), `services/podcast_events.{hpp,cpp}`, render part of `services/podcast_service.cpp`, render routes in `api/podcast_routes.cpp`, `api/stream_support.hpp` (SSE helpers shared with lessons), repository render methods. Tests: `episode_test`, `podcast_render_test`, additions to `podcast_repository_test`.

## 6. Code
See the files. Constants: pause 400 ms; episode at most 40 minutes.

## 7. Important code explained
- Joining works on 16-bit samples, so the join is exact copying, no re-quantising.
- Every turn has its own content-hash file, so identical audio is stored once and URLs never change meaning.
- Edit rule: a turn keeps its audio only if speaker and text are unchanged; changing any voice drops all audio (it was spoken by other voices). Both rules live in the repository, in one transaction.
- Cancel and failure are recorded once (`WHERE render_status = 'rendering'`), so a late cancel cannot undo a finished episode.
- A stored turn file that is missing or damaged is simply voiced again instead of failing the episode.
- Calibration: the words-per-minute constant went from 150 to 180 after the first real measurement.

## 8. Run
Start the server with `PODCLASS_TTS_MODEL_DIR` set to the Kokoro multi-language model, create an episode, then `POST /api/v1/podcasts/{id}/render` and `GET .../events`. The finished file is at `audio.url`.

## 9. Expected output
Real server, real Kokoro, fixed 61-word script from a fake model: 6 turns in 3 distinct voices voiced in 8 s into one 19.92 s, 24 kHz episode (turn audio 17.9 s + five 0.4 s pauses). Sample: `docs/podcast-sample/three-host-battery-sample.wav`.

## 10. Debug
- `503 voice_unavailable`: no TTS model configured, or the engine cannot speak that language.
- `audio.status = failed`: read `audio.error`; the script is kept, render again.
- Edit or delete gives `409`: the episode is being voiced; cancel first.

## 11. Test
475 unit + 26 integration tests under ASan/UBSan. New: WAV round trip and rejection of damaged files; pauses only between turns; per-role voices (3 distinct speakers, 2 for 2 hosts); episode length = turns + pauses; event stream order, resume, replay after restart; edit re-voices one turn only; voice change re-voices all; no voice -> 503; failure recorded then retry works; cancel, and edit/delete refused while voicing.

## 12. Honest limits
- Speaking pace (about 184 words per minute with pauses) comes from ONE short sample; "length within 10% of target" is not proven yet. Task 6 measures it on real-model scripts.
- Hindi voicing is tested with a fake engine only; the Hindi voices themselves were covered in Phase 6 (native-speaker rating still open).
- Pauses are a fixed 400 ms; no crossfade or background music.

## 13. Next module
Task 5 is the web studio: create, edit script, choose voices, watch progress, play and download.

## 14. GitHub
Commit "Phase 8 Task 4" on `main` after the secret scan.
