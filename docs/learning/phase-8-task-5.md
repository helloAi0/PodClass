# Phase 8, Task 5 — The web podcast studio

## 1. Concept
The person needs to do five things without touching the API: start a podcast from notes, read and edit what the hosts say, choose voices, voice the episode, and listen or download it. The page is a thin, honest view of the server's state: it never pretends something is voiced when the server says otherwise.

## 2. Architecture
Two pages behind the hash router: `#/podcast` (`PodcastStudioPage`: create + earlier podcasts) and `#/podcast/pod_...` (`PodcastPage`: script, voices, episode). `usePodcast` loads the podcast and polls once a second while the server is writing or voicing. `api/client.ts` gains nine podcast calls whose answers are checked against the expected shape.

## 3. Workflow
Create -> episode page "Writing the script…" -> script appears (editable) -> Save script (rules checked by the server) -> Voice the episode -> "Voicing the episode: 2 of 6 parts done" -> player + download link. Editing or changing a voice sends the episode back to "not voiced"; only changed turns are re-voiced.

## 4. Technology
React 19 + TypeScript strict, native `<audio controls>` (accessible, Range-capable), Vitest + Testing Library, Playwright + axe.

## 5. Files
`src/api/types.ts`, `src/api/client.ts` (podcast calls), `src/router.ts`, `src/podcast/usePodcast.ts`, `src/podcast/roles.ts`, `src/pages/PodcastStudioPage.tsx`, `src/pages/PodcastPage.tsx`, nav link in `src/App.tsx`, styles, `e2e/mock-backend.mjs` (podcast endpoints), tests: `PodcastPages.test.tsx`, `roles.test.ts`, `client.test.ts`, `router.test.ts`, `e2e/podcast.spec.ts`.

## 6. Code
See the files.

## 7. Important code explained
- Polling, not the event stream, on purpose: the page needs the whole podcast anyway, one small request a second is cheap and has no reconnect states. The event endpoint remains for other clients.
- The editable copy (`draft`) is created once and never overwritten by polling, so typing is never lost; "Discard changes" resets it.
- Playback follows the episode with the turn lengths plus the fixed 400 ms pause, so the current speaker is marked (`aria-current`) without extra server calls. "Play from …" jumps the player to a turn.
- Only `/api/v1/audio/<64 hex>.wav` addresses reach the `<audio>` element (same rule as lessons).
- The server's refusal text (for example the list of script problems) is shown as is, in a live `alert` region.

## 8. Run
`npm run dev` with the backend running; open "Podcast studio".

## 9. Expected output
Journey: notes -> three hosts -> edit -> refused script explained -> voice clash explained -> voicing progress -> 6 parts -> playable, downloadable WAV (the file starts `RIFF…WAVE`).

## 10. Debug
- "Voicing failed": the message from the server is shown; Voice the episode again.
- Nothing happens after Write the podcast: server not running (the page says it cannot reach it).
- No voice list: the voice picker hides; default voices are used.

## 11. Test
221 unit tests (new: client calls and shape checks, id validation, timing helpers, both pages incl. editing, refusal, progress, cancel, failure, highlight, voices, delete). 16 browser tests (4 new, with axe accessibility scans and a 360 px phone width). The main journey was also run against the REAL C++ server with real Kokoro voices (fake LLM): passed in 12 s.

## 12. Honest limits
- The script text in that real-server run came from a fake model; script quality with a real model is unmeasured.
- Only desktop Chromium was run; no real phone, Safari or Firefox.
- The episode page does not stream audio while voicing; the player appears when the whole episode is ready.
- Hinglish podcasts are not offered.

## 13. Next module
Task 6: measure episode lengths against the target with real voices, run the two- and three-host acceptance checks, and write `docs/PHASE_8_REVIEW.md` (Task 7).

## 14. GitHub
Commit "Phase 8 Task 5" on `main` after the secret scan.
