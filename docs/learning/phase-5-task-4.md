# Phase 5, Task 4 — Web UI for the Tutor

## 1. Concept
The student taps **✋ Ask**; the sound stops at once; a panel opens where they type a question or tap a quick action ("Explain it simpler", "Go deeper", "Give an example", "Quiz me"). The answer appears as a card (text with typeset maths) and is spoken. **Resume** continues the lesson at the exact second it was stopped.

## 2. Architecture
```mermaid
flowchart LR
    PB["PlayerBar ✋ Ask"] --> LP["LessonPage"]
    LP --> PC["PlayerController (lesson audio)"]
    LP --> UT["useTutor (state, polling 700 ms)"]
    UT --> API["ApiClient /tutor"]
    LP --> TP["TutorPanel"] --> AA["AnswerAudio (own audio element)"]
```

## 3. Workflow
```
✋ → controller.place() + pause()  (sync, sound stops)  → POST /interrupt {segment, ms}
type + Ask → POST /questions (202) → poll GET /tutor every 700 ms → answer ready
answer card + autoplay → Resume → POST /resume → controller.start(resume_at)
```

## 4. Technology
React 19, `useSyncExternalStore` for the player, plain `fetch` through the typed client, Vitest + Testing Library (fake timers), Playwright. No new dependency. **Why polling at 700 ms?** The gateway allows 5 requests/s per IP; polling at 100 ms got `429` in the first real run.

## 5. Files
```
src/tutor/useTutor.ts, TutorPanel.tsx      src/pages/LessonPage.tutor.test.tsx (13)
src/api/{types,client}.ts                  src/player/{PlayerController,PlayerBar}.ts(x)
e2e/mock-backend.mjs (tutor endpoints)     e2e/lesson.spec.ts (journey)
```

## 6. Complete code
In the repository.

## 7. Important code explained
- **Stop first, tell the server second.** `interrupt()` pauses synchronously and only then POSTs; a test holds the server's reply back and checks the audio is already paused.
- **Client is authoritative about position.** The student may seek, so the server accepts any existing segment index (backend change in this task).
- **Bytes, not characters.** The counter uses UTF-8 length: 667 Hindi letters are 2001 bytes and are refused locally, like the server would.
- **Answers are text.** `RichText` never injects HTML; a test feeds `<img onerror>` and `<script>` and sees them as text. Audio addresses not starting with our own `/api/v1/audio/` are never played.
- **Server details stay hidden:** a failed answer says "could not answer this one", not the provider's error.
- **No tutor, no panel:** a 404 hides everything, so the lesson page still works against an older server.

## 8. Run
```powershell
cd frontend; npm ci; npm test; npm run build; npm run test:e2e
```
Real backend: see `e2e/README.md` (server needs an LLM key or local model).

## 9. Expected output
153 unit tests and 8 e2e tests pass. In the app: ✋ Ask → panel "The lesson is paused at part 1, 0:04" → answer card → Resume continues at 0:04.

## 10. Debug common problems
- 429 while waiting: something polls faster than 500 ms.
- Answer never appears: server log; the panel stops after 5 failed polls and shows an error.
- No sound for the answer: browsers block autoplay until a click; the card has its own play button.
- Panel missing: the server has no `/tutor` (older build).

## 11. Test
`npx vitest run`, `npx playwright test`. The journey also passed against the real C++ server with Kokoro voice and a scripted LLM.

## 12. Connection to next module
Task 5 measures what this UI promises: sound stops ≤ 200 ms after the tap, ten questions keep their context, and the whole path works end to end. It may also split the answer voicing sentence by sentence (the first real run took ~8 s to the first sound).

## 13. GitHub workflow
Commit `Phase 5 Task 4: tutor web UI` on `main`; CI runs backend and frontend on Windows and Linux including e2e.
