# Phase 4, Task 3 — The Audio Player: Queue, Auto-advance, Seek and Speed

## 1. The concept — "One audio element, one small state machine"

A lesson is several short WAV files. The player must make them feel like **one** listening session: start on a click, move to the next part by itself, **wait** if the next part is not made yet, and let the listener pause, seek and change speed. The rules live in a small framework-free class, `PlayerController`, so they can be tested without a browser; React only subscribes to it.

Browsers **block autoplay**: sound may start only after a user gesture. So nothing plays until the user presses **Listen**; after that, auto-advance is allowed.

## 2. The architecture

```
LessonPage ── usePlayer(api, segments, complete) ──► PlayerController ──► ONE <audio>
     │                │ useSyncExternalStore               ▲  events: playing · pause · ended · timeupdate · error …
     │                └─ playlist = segments with a valid audio_url (api.audioUrl allow-list)
     ├─ SegmentCard  (highlight = player.currentIndex, "Play from here")
     └─ PlayerBar    (Listen/Pause, previous, next, seek slider, speed, status)  ← fixed at the bottom
```

## 3. The workflow (states)

`idle → loading → playing → (paused) → … → finished`, plus `waiting` and `error`.

1. **Listen** → `start()` plays the first part (`loading`, then `playing`).
2. A part **ends** → the next part with audio starts by itself.
3. No next part yet and the lesson is still generating → `waiting`; when `segment.ready` adds a part, playback continues at once.
4. No next part and the lesson is complete → `finished` (the button becomes "Listen again").
5. Parts without audio (text-only lessons) are **not in the playlist**; if none has audio, the player is not shown.

## 4. The technology

| Piece | Choice | Why |
| :--- | :--- | :--- |
| Element | one `HTMLAudioElement` (`new Audio()`) | simplest, works on every browser |
| Speed | `playbackRate` **and** `defaultPlaybackRate` | the default survives loading the next file |
| React link | `useSyncExternalStore(controller.subscribe, controller.getState)` | the external store is the source of truth |
| StrictMode | `attach()` / `detach()` instead of a one-way `dispose()` | React runs effect, cleanup, effect again in development |
| Testing | `FakeAudio` implementing `AudioLike` | fire `playing`/`ended` by hand |

## 5. Folder and files

```
src/player/PlayerController.ts  (+ test, 19)   usePlayer.ts   PlayerBar.tsx
src/test/FakeAudio.ts
src/pages/LessonPage.tsx (player wired in, 8 new tests)   src/styles.css (fixed bottom bar)
```

## 6. Complete code

In the repository. The heart, what happens when a part ends:

```ts
private advance(): void {
  const next = this.items.find((i) => current === null || i.index > current);
  if (next) this.playItem(next);                 // auto-advance
  else if (this.complete) this.set({ status: "finished" });
  else { this.waitingAfter = current; this.set({ status: "waiting" }); }   // part not made yet
}
```

## 7. Important code explained

- **Pause before ended.** The browser fires `pause` just before `ended`; the controller ignores that `pause` (`audio.ended` is true), otherwise every part end would look like a user pause and stop the lesson.
- **`AbortError` is not an error.** Starting part 2 interrupts the promise of part 1's `play()`; that is expected and ignored. `NotAllowedError` (autoplay blocked) becomes "paused", not a failure.
- **Previous** restarts the current part if more than 3 seconds were played, else goes back one part (the usual media-player rule).
- **Seek is per part** (the slider shows the current part). Seeking a whole lesson needs one audio timeline; that is a later optimisation.
- **Safety:** only URLs accepted by `api.audioUrl` (`/api/v1/audio/<64 hex>.wav`) reach the player (tested: an `https://evil.example/x.wav` part gives no player).
- **Accessibility:** buttons have text/labels, the slider has `aria-valuetext` ("0:02 of 0:03"), two named live regions ("Lesson status", "Player status"), the current card has `aria-current`, controls are at least 44 px high.
- **Highlight and re-renders:** `SegmentCard` is `memo`-ised, so the 4-per-second `timeupdate` does not re-render every card (and every equation).

## 8. Run it

```powershell
cd frontend
npm test                # 90 tests
npm run dev             # with the backend running, create a lesson, press Listen
```

## 9. Expected output

After **Listen**: the first card gets a blue outline, the bar shows "⏸ Pause", the slider moves, "Part 1 of 3". When it ends, the outline moves to part 2 without a click. At the end: "Part 3 of 3 · Finished" and "Listen again".

**What was actually run (Linux sandbox):** typecheck, 90 tests, build. A **real headless Chromium** (muted) against the real server and the real Kokoro voice: pressed **Listen while the lesson was still being generated**; part 1 played, then parts 2 and 3 followed by themselves at 2× speed. Event log (seconds): part 1 `playing` 4.69 → `ended` 6.49; part 2 `loadstart` 6.50 → `playing` 6.53 (**30 ms gap**); `ended` 7.91; part 3 `playing` 7.97 (**60 ms gap**). The speed chosen at 2× stayed for later parts; 0 console errors; the screenshot shows the highlighted card, the fixed bar and "Finished". **Not run:** actually *hearing* the audio (the sandbox has no speakers; I verified the media events and durations 3.13 s / 2.61 s / 2.36 s, not the sound), the "waiting" state in a real browser (the voice was faster than playback here; it is tested with the fake audio), iOS Safari, Windows.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| Nothing plays automatically on page load | by design: browsers require a click; press **Listen** |
| Audio stops after each part | a `pause` handler treating the end-of-part pause as a user pause (guarded by `audio.ended`) |
| Speed resets on the next part | set `defaultPlaybackRate` as well as `playbackRate` |
| Different tabs play at once | not handled yet (each tab has its own player) |
| "Audio problem" | the file could not be fetched or decoded; press Play to retry |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `PlayerController.test.ts` (19) | no autoplay, advance, wait/continue, finish, skip text-only, pause/resume, ended-pause rule, seek clamp, speed kept, next/previous, errors (incl. autoplay blocked, AbortError), detach/attach |
| `LessonPage.test.tsx` (+9) | Listen starts part 1 and highlights it, highlight moves, play from a card, controls, waiting then continue, text-only lesson, foreign URL, leaving the page stops sound, StrictMode |

## 12. How it connects to the next module

**Task 4:** remember where you were. Save the lesson list and the **position** (part and second) so that a refresh, or opening the app tomorrow, offers "Continue". Storage: IndexedDB for lessons metadata (no audio bytes; the server keeps those), `localStorage` only for light flags.

## 13. GitHub workflow

Commit: `feat(phase-4): audio player with queue, auto-advance, seek and speed`; the `frontend` workflow runs on Windows and Linux.

---

### Interview questions

1. *Why can't the app start audio automatically?* → Browser autoplay policy needs a user gesture; later parts may auto-start because the element was already started by the user.
2. *Why a controller class outside React?* → The rules (queue, waiting, errors) are testable with a fake audio element; React just renders its state via `useSyncExternalStore`.
3. *What does `ended` look like in the DOM?* → A `pause` event first, then `ended`; code must not confuse them.
4. *How do you keep playback speed across files?* → `defaultPlaybackRate` is applied to each newly loaded source.
