# Phase 4, Task 4 — Remembering: Recent Lessons and "Continue where you stopped"

## 1. The concept — "The server keeps the lesson; the browser keeps the bookmark"

A lesson and its audio already live on the server (Phase 3), so a refresh can always reload them. What the server does not know is **where you were listening**. That small "bookmark" belongs in the browser: **IndexedDB**, the browser's built-in database. We store only:

- a short list of lessons opened here (id, title, last-opened time),
- per lesson: the part number and second where the listener stopped.

We do **not** store the notes you pasted or any audio. Storage is always **best-effort**: it can be missing, full or blocked (private window). Then the app works exactly as before, just without "Continue".

Browsers also forbid starting sound without a click, so after a reload we **offer** a "Continue from part 2 (0:41)" button instead of resuming by itself.

## 2. The architecture

```
LessonStore (interface)
 ├─ IdbStore      real IndexedDB, database "podclass" v1: stores lessons, positions
 ├─ MemoryStore   fallback + tests
 └─ createStore() wraps either: never throws, falls back to memory

LessonPage ── usePlaybackMemory(store, lessonId, title, playerState)
                 • touchLesson when the lesson has loaded     • getPosition once → "Continue" offer
                 • savePosition: every 5 s, on pause/part change, when the tab is hidden/closed
                 • clearPosition when the lesson has been heard to the end
InputPage ── RecentLessons(store): links, "continue from part N (m:ss)", Remove
```

## 3. The workflow

1. Open a lesson → once loaded (title known) it is added to the list; a 404 lesson is **not** remembered, and one that vanished is **removed**; a merely unreachable server changes nothing.
2. While listening, the position is saved at most every 5 seconds, plus on pause, on a new part, and on `visibilitychange`/`pagehide`.
3. Reload or come back later: the lesson page offers **Continue from part 2 (0:41)**; the click starts that part and, once its length is known, jumps to the second (never to the last half-second).
4. Finishing the lesson clears the bookmark.
5. The home page lists recent lessons with the same "continue" hint and a **Remove** button.

## 4. The technology

| Piece | Choice | Why |
| :--- | :--- | :--- |
| Database | IndexedDB, hand-written 60-line wrapper | no library; two tiny stores |
| Schema | `DB_VERSION = 1`; `onupgradeneeded` creates `lessons` (key `id`) and `positions` (key `lessonId`) | later versions add `if (oldVersion < 2)` steps |
| Limit | at most 50 lessons; the oldest go, with their positions | storage stays bounded |
| Tests | `fake-indexeddb` runs the **same test suite** against `MemoryStore` and `IdbStore` | one contract, two implementations |
| `localStorage` | not used for this | it is synchronous and cannot hold structured lists well |

## 5. Folder and files

```
src/storage/store.ts  memoryStore.ts  idbStore.ts  createStore.ts  stores.test.ts
src/player/usePlaybackMemory.ts      (PlayerController.start(part, seconds); PlayerBar "Continue")
src/pages/RecentLessons.tsx (+ test)  InputPage / LessonPage / App (store wired in)
src/lesson/lessonState.ts (notFound flag)
```

## 6. Complete code

In the repository. The rule that protects the bookmark:

```ts
// duration === 0 means the part is still loading; saving position 0 would overwrite a good saved spot.
if (state.currentIndex !== null && state.duration > 0 && state.status !== "error") {
  void store.savePosition(lessonId, state.currentIndex, state.position);
}
```

## 7. Important code explained

- **Never throw from storage.** `createStore` wraps every call; on any error it returns an empty result. A full disk must not stop a lesson from playing (tested by making every transaction throw).
- **Why not save position 0 while loading?** After "Continue" the part is loading with position 0 for a moment; saving then would erase the bookmark. Tested.
- **Pending seek.** Setting `currentTime` before the file's length is known is unreliable, so the controller remembers the target and applies it at `loadedmetadata`.
- **Not worth offering** a spot in part 1 under 3 seconds, or a part that no longer exists in the lesson.
- **Privacy:** titles are generated from the user's notes, so they are local-only data; the page says "not your notes". Clearing site data removes everything. There are no accounts yet, so another browser or device starts empty (accounts come with the later authentication phase).
- **A test-only trap found on the way:** in development React StrictMode creates the audio element twice; my probe script looked at the wrong one first. Not a product bug, but a reminder to pick the instance with a `src`.

## 8. Run it

```powershell
cd frontend
npm test            # 123 tests
npm run dev         # backend running; create a lesson, press Listen, pause in part 2, reload the page
```

## 9. Expected output

After the reload the player bar shows **Listen** and **Continue from part 2 (0:41)**. The home page shows "Your recent lessons" with "Ohm's law · continue from part 2 (0:41)" and **Remove**.

**What was actually run (Linux sandbox):** typecheck, 123 tests, production build (506 kB, 155 kB gzipped). A **real headless Chromium** against the real server (real Kokoro voice): created a lesson, played part 2 for 1 s and paused; **reloaded the page**; the bar offered "Continue from part 2 (0:01)"; clicking it played the right file and resumed at **1.0 s**; the home page listed the lesson with the continue hint; a **fresh browser profile** showed no list; `indexedDB.databases()` reported `podclass v1`; no console errors. **Not run:** Windows/Safari/Firefox, a full-storage condition in a real browser (simulated in tests only), two tabs writing at once (last write wins), `pagehide` on a real tab close (the 5-second timer is the safety net; a close may lose up to ~5 s).

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| No "Continue" after reload | the browser blocks IndexedDB (private window) or the lesson was finished (bookmark cleared) |
| "Continue" resumes at 0:00 | the file's length was not known when seeking; the controller applies the seek at `loadedmetadata` |
| Old titles remain | use **Remove**, or clear site data |
| Test fails with `IDBDatabase is not defined` | import it from `fake-indexeddb`; jsdom has no IndexedDB |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `stores.test.ts` (19) | the same 7 behaviours on `MemoryStore` and `IdbStore`: order, titles, limit, overwrite/clear, remove, nonsense seconds, 50-lesson cap; reopening the database keeps data; `createStore` falls back and never throws, even when every transaction fails |
| `PlayerController.test.ts` (+3) | seek after the length is known, never the last half-second, no stale seek |
| `LessonPage.test.tsx` (+8) | remembers titles, forgets vanished lessons but not unreachable ones, offers and performs Continue, no offer for the very start or a missing part, saves while listening/on pause/when hidden, clears when heard, does not overwrite while loading |
| `RecentLessons.test.tsx` (3) | empty, links with continue info, remove |

## 12. How it connects to the next module

**Task 5:** polish and guard. A responsive check at 360 px and 1440 px, an automated **bundle check in CI** that fails if anything that looks like an API key or a private address is in `dist/`, and one **Playwright end-to-end test** that starts the real backend with fakes and drives a browser through create → listen → reload → continue.

## 13. GitHub workflow

Commit: `feat(phase-4): recent lessons and continue-where-you-stopped`; the `frontend` workflow runs on Windows and Linux.

---

### Interview questions

1. *Where should "where I stopped" live: server or browser?* → Without accounts, the browser (IndexedDB); with accounts it would move to the server so devices share it.
2. *Why can't the app resume sound automatically after a reload?* → Autoplay policy; it offers a button instead.
3. *How do you keep storage failures from breaking the app?* → One wrapper that never throws and falls back to memory; tested with a failing backend.
4. *Why test two implementations with the same suite?* → The interface is the contract; the in-memory fake must behave like the real database.
