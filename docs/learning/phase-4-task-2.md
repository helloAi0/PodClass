# Phase 4, Task 2 — The Screens: Input Page, Lesson View and Equations

## 1. The concept — "Show text as text, equations as equations, and never trust the markup"

The lesson text comes from an AI model, so it is **data, not code**. The screen must turn it into something readable (real equations with KaTeX, code in a code box) **without ever letting the text become HTML**. The design is: *parse into tokens, then render each token with React*. React escapes text by itself; the only HTML we inject is the output of KaTeX, with its `trust` option off.

## 2. The architecture

```
App ── useRoute() (URL hash)
 ├─ #/                 → InputPage ── api.createLesson() ─► location.hash = #/lesson/<id>
 └─ #/lesson/lsn_…     → LessonPage ── useLesson()  (Task 1)
                              └─ SegmentCard ─► RichText(display_text) ─► parseRichText() → tokens
                                                   text | inlineMath | blockMath | codeBlock | inlineCode
```

The lesson id lives in the URL, so a **refresh reopens the same lesson** and the back button works. No router library is needed for two pages.

## 3. The workflow

1. User pastes notes, picks language and level, presses **Create lesson** (disabled when empty or over 20,000 characters).
2. `POST /lessons` → `202` → the app moves to `#/lesson/<id>`.
3. `LessonPage` shows "Preparing your lesson… (N parts so far)"; each `segment.ready` adds a card at once.
4. A card shows the part's kind, the **rendered** `display_text`, and a collapsible "What is said aloud" (`spoken_text`).
5. **Stop** calls the cancel endpoint; the stream then reports `lesson.cancelled`.
6. A finished lesson (also after refresh) is shown from one `GET`.

## 4. The technology

| Piece | Choice | Why |
| :--- | :--- | :--- |
| Math | KaTeX 0.19.1, `trust:false`, `maxExpand`, `maxSize` | fast, offline, no server; `trust:false` disables `\href`, `\includegraphics`, `\htmlClass` |
| Parsing | one regular expression → tokens | no Markdown library, so no HTML surface |
| Routing | `location.hash` + `hashchange` | refresh and back button work with the plain static file server |
| Styling | one CSS file, mobile-first, `prefers-color-scheme` dark mode | 360 px base, extra room from 768 px |
| Fonts | KaTeX fonts are bundled by Vite (served by us) | no third-party request |

## 5. Folder and files

```
src/rich/parseRichText.ts  RichText.tsx          (+ tests)
src/pages/InputPage.tsx  LessonPage.tsx          (+ tests)
src/router.ts  App.tsx  App.test.tsx  styles.css
```

## 6. Complete code

In the repository. The recognised formats (what the lesson prompt asks the model for):

| Written as | Shown as |
| :--- | :--- |
| `$$V = I R$$` or `\[ … \]` | centred equation |
| `$x$` or `\( x \)` | equation inside a sentence |
| ```` ```python … ``` ```` | code block (never parsed for math) |
| `` `f(x)` `` | inline code |
| `It costs $5 and $6` | plain text (a `$` followed by a space or a digit-after rule is not math) |
| unclosed `$$V = I R` | plain text |

## 7. Important code explained

- **Token list, not HTML string.** `<script>` in a lesson stays visible text (test: no `<img>`/`<script>` elements appear).
- **`dangerouslySetInnerHTML` is used in exactly one place**, for KaTeX's own output. Tests check that `\href{javascript:…}`, `\includegraphics` and `\htmlClass` do not produce links, images or classes.
- **Broken LaTeX** (`\frac{1}{`) renders KaTeX's error display instead of crashing (`throwOnError:false`).
- **Characters, not UTF-16 units:** the counter uses code points like the backend (`😀😀` is 2, not 4).
- **Friendly errors:** network failure → "Cannot reach the PodClass server. Is it running?"; 429 → "server is busy"; other errors show the server's message.
- **The counter and button follow the same rule as the server**, but the server stays the authority (a user can bypass the browser).
- **Honest labels:** Hindi and Hinglish are marked "text only for now" because their voices arrive in Phase 6.

## 8. Run it

```powershell
cd frontend
npm ci
npm test            # 62 tests
npm run build
# two terminals:
cd backend ; .\build\dev\podclass_server.exe --port 8080     # needs GEMINI_API_KEY in backend\.env
cd frontend ; npm run dev                                    # open http://localhost:5173
```

## 9. Expected output

`Tests 62 passed (62)`. In the browser: paste notes → **Create lesson** → cards appear one by one; the "Equation" part shows *V = IR* typeset; "Lesson ready" at the end; reload the page and the lesson is still there.

**What was actually run (Linux sandbox):** typecheck, 62 tests, production build. A **real headless Chromium** against Vite + the real C++ server (fake LLM, real Kokoro voice) at **360 px and 1440 px**: typed notes, chose level, created the lesson, waited for "Lesson ready": 3 parts, 1 rendered equation, no `$$` left in the text, no horizontal scrolling, no console errors; after a page reload the same 3 parts came back. I looked at both screenshots (equation typeset, cards readable on the phone width). **Not run:** a real LLM (the lesson text was scripted), Windows locally (CI), a screen reader, Hindi text.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| Dollar signs show instead of an equation | the text is not closed (`$$…` without the end) or the model wrote another notation |
| "Cannot reach the PodClass server" | backend not running, or `PODCLASS_BACKEND` points elsewhere |
| Page blank after refresh on a deep link | the app uses `#/lesson/<id>`; a path like `/lesson/<id>` is not supported |
| KaTeX fonts missing | run `npm ci` again; the fonts are inside the build output |

## 11. Test the feature

| Test file | Proves |
| :--- | :--- |
| `parseRichText.test.ts` (9) | every format, prices stay text, code is never math, unclosed delimiters, HTML stays text |
| `RichText.test.tsx` (6) | real KaTeX markup, code untouched, no HTML injection, no links from LaTeX, broken LaTeX survives |
| `InputPage.test.tsx` (7) | disabled until text, sends language/level, character limit, busy/400/network messages |
| `LessonPage.test.tsx` (7) | live parts, finished lesson, no-audio note, stop, failure reason, missing lesson, reconnect hint |
| `router.test.ts` (2), `App.test.tsx` (4) | id validation, refresh restore, back button |

## 12. How it connects to the next module

**Task 3 — the audio player.** The cards already carry `audio_url`. We add a queue: the **first click** starts playback (browsers forbid autoplay), then segments play one after another while later ones are still being made; play/pause, seek, speed, and the current card is highlighted.

## 13. GitHub workflow

Commit: `feat(phase-4): input page, lesson view and KaTeX rendering`; the `frontend` workflow runs on Windows and Linux.

---

### Interview questions

1. *How do you display AI-generated text safely?* → Parse into tokens, render with React (escaped); only KaTeX output is injected, with `trust:false`.
2. *Why does `It costs $5 and $6` not become math?* → The `$…$` rule needs no space after the opening `$` and no digit after the closing one.
3. *Why a hash route?* → Refresh and the back button work without server rewrites.
4. *Why count code points?* → The backend counts Unicode characters; UTF-16 units would disagree for emoji.
