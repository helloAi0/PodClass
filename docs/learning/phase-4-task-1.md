# Phase 4, Task 1 — The Web App Foundation: Vite, a Typed API Client and the Live-Lesson Hook

## 1. The concept — "Build the data layer before the screens"

The browser app has two jobs: **talk to the backend correctly** and **show the result**. We do the first one first and test it without any screen. Two ideas matter:

- **The server's replies are data you must check.** TypeScript types disappear at run time, so every response is validated by a parser before the rest of the app sees it.
- **One lesson = one snapshot + a stream of changes.** `GET` gives the snapshot; Server-Sent Events add segments as they are voiced. A small pure function (a *reducer*) merges them, so the screen only ever sees one consistent object.

## 2. The architecture

```
React component ──► useLesson(api, id) ──► api.getLesson()  (snapshot)
                          │
                          └─► EventSource(/api/v1/lessons/{id}/events)
                                   │  lesson.title · segment.ready · lesson.completed/failed/cancelled
                                   ▼
                          lessonReducer(state, action)   (pure, unit-tested)
```

In development the page and `/api` share one origin: **Vite proxies `/api` to the C++ server**. No backend address, URL or key is compiled into the bundle.

## 3. The workflow

1. `useLesson` calls `GET /lessons/{id}`. A 404 becomes "This lesson does not exist."
2. If the lesson is `generating`, it opens an `EventSource`; otherwise the GET is the whole story (no stream).
3. Each event → `JSON.parse` (bad JSON is dropped) → `dispatch` → the reducer inserts the segment **by index** (replays after a reconnect cannot duplicate it).
4. A terminal event closes the `EventSource` (otherwise the browser would reconnect forever).
5. Unmounting aborts the fetch and closes the stream.

## 4. The technology

| Piece | Version (pinned exactly) | Why |
| :--- | :--- | :--- |
| React | 19.3.1 | components + `useReducer`/`useEffect` |
| TypeScript | 7.0.2, `strict`, `noUncheckedIndexedAccess`, `exactOptionalPropertyTypes` | the compiler finds missing cases |
| Vite | 8.4.1 | dev server, `/api` proxy, production build |
| Vitest + Testing Library + jsdom | 5.1.2 / 16.3.3 / 31.0.1 | fast tests without a browser |
| `EventSource` | built into browsers | automatic reconnect and `Last-Event-ID` for free |

## 5. Folder and files

```
frontend/
  package.json  tsconfig.json  vite.config.ts  index.html
  src/main.tsx  App.tsx
  src/api/types.ts  client.ts  client.test.ts
  src/lesson/lessonState.ts  useLesson.ts  lessonState.test.ts  useLesson.test.tsx
  src/test/setup.ts  fakes.ts
.github/workflows/frontend.yml
```

## 6. Complete code

In the repository. The core of the reducer:

```ts
export function mergeSegment(segments: readonly Segment[], segment: Segment): Segment[] {
  const without = segments.filter((s) => s.index !== segment.index);
  without.push(segment);
  return without.sort((a, b) => a.index - b.index);
}
```

## 7. Important code explained

- **`ApiError`** has one shape for HTTP errors (`status > 0`, from the backend's envelope), network failures (`status 0`, `code "network"`) and shape errors (`"bad_response"`), so screens handle failures in one place.
- **`audioUrl()` accepts only `/api/v1/audio/<64 hex>.wav`.** The server's text is data: a compromised or buggy response cannot make an `<audio>` element load `https://evil…` or `javascript:`.
- **`encodeURIComponent` on ids** stops `../x?y` from changing the request path.
- **Finished lessons are final:** a late `lesson.failed` cannot turn a `completed` lesson into a failed one.
- **Events that arrive before the snapshot are kept** (the two requests race).
- **`EventSourceLike`** is injected, so the hook is tested with a scripted fake and no network.

## 8. Run it

Node 22 or newer (check with `node -v`).

```powershell
cd frontend
npm ci
npm run typecheck
npm test                  # 27 tests
npm run build             # dist/
# Development: start the backend (see Phase 3), then
npm run dev               # http://localhost:5173 ; /api is proxied to http://127.0.0.1:8080
# another backend address:  $env:PODCLASS_BACKEND="http://127.0.0.1:8081"; npm run dev
```

## 9. Expected output

`Tests 27 passed (27)`, then a build of about 220 kB (68 kB gzipped) because only React is in it so far.

**What was actually run (Linux sandbox):** typecheck, 27 tests, production build. A **real browser check**: Vite dev server proxying to the real C++ server (fake LLM + real Kokoro voice); headless Chromium imported `src/api/client.ts`, created a lesson, listened with `EventSource` and received `lesson.title` 1.02 s, `segment.ready` 2.56 / 3.99 / 5.28 s, `lesson.completed` 5.28 s (so the stream is **not** buffered by the proxy), then fetched `audio_url` with `Range: bytes=0-43` → **206**, `RIFF`, `Content-Range: bytes 0-43/150260`. **Not run:** Windows locally (CI runs Windows and Linux), a real LLM.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| `npm ci` fails: Node too old | install Node 22 LTS or newer |
| Page loads but calls fail with 404/502 | the backend is not running or `PODCLASS_BACKEND` is wrong |
| Events arrive all at once | a proxy is buffering; the backend sends `X-Accel-Buffering: no`, and Vite's proxy passes the stream through |
| `bad_response` errors | backend and `types.ts` disagree: fix whichever is wrong against `API_SPECIFICATION.md` |
| Segments listed twice | must not happen (tested); check the reducer if you change it |

## 11. Test the feature

| Test file | Proves |
| :--- | :--- |
| `client.test.ts` (11) | JSON POST, error envelope → `ApiError`, shape validation, id encoding, network and non-JSON errors, list, cancel, audio URL allow-list |
| `lessonState.test.ts` (8) | merge/dedupe/order, finished lessons are final, failure, malformed/unknown events, early events kept |
| `useLesson.test.tsx` (8) | no id, finished lesson (no stream), live follow + close, reconnect states, bad event, 404, unmount, late answer |

## 12. How it connects to the next module

**Task 2:** the screens. An input page (paste notes, language, level, **Create lesson**), then the lesson view that renders `display_text` with **KaTeX** (so `$$V = I R$$` becomes a real equation) while the narration (`spoken_text`) says it in words.

## 13. GitHub workflow

Commit: `feat(phase-4): Vite + React + TypeScript scaffold, typed API client and live lesson hook`; CI now has a `frontend` workflow (Windows and Linux, Node 22).

---

### Interview questions

1. *Why validate API responses at run time if you use TypeScript?* → Types are erased at run time; the network is untrusted input.
2. *How does the UI avoid duplicate segments after an SSE reconnect?* → The reducer keys segments by `index`.
3. *Why close the `EventSource` on a terminal event?* → It would reconnect and replay a finished stream forever.
4. *Why a dev proxy instead of CORS?* → Same origin in dev and production; no CORS surface; the backend address never enters the bundle.
