# Phase 4, Task 5 — Guard Rails: Bundle Check, Real-Browser End-to-End Test, Layout and Accessibility

## 1. The concept — "Make the promises checkable by a machine"

Phase 4 made three promises: **no API key reaches the browser**, **it works on a 360 px phone and a 1440 px desktop**, and **the whole journey works** (paste → listen → reload → continue). Promises that only a person checks get forgotten. This task turns each into an automatic check that runs on every push, on Windows and Linux.

## 2. The architecture

```
npm run build ─► tsc ─► vite build ─► scripts/bundleCheck.mjs dist     (fails on key patterns, backend env names, private addresses, source maps)
npm run test:e2e ─► Playwright ─► Chromium ─► vite preview (production build, port 4173)
                                                   └─ /api proxied ─► e2e/mock-backend.mjs (port 18181)  OR  the REAL C++ backend
```

The end-to-end test runs against the **production build**, not the dev server: that is what users get.

## 3. The workflow

1. Build; the build itself runs the bundle check (a leak fails the build, not a later review).
2. Playwright starts the mock backend and `vite preview`, opens real Chromium and runs 7 tests.
3. In CI the same steps run on `windows-latest` and `ubuntu-latest`; a failing run uploads the Playwright report and trace.

## 4. The technology

| Piece | Choice | Why |
| :--- | :--- | :--- |
| Bundle check | 60-line Node script, regular expressions, unit-tested | no dependency; runs anywhere |
| E2E | `@playwright/test` 1.63.0 (pinned with `playwright-core`) | real Chromium, auto-waiting assertions |
| Accessibility | `@axe-core/playwright` 4.11.0 | finds contrast, label, role and name problems |
| Mock backend | `e2e/mock-backend.mjs` (Node `http`) implementing `API_SPECIFICATION.md` | CI needs no C++ build |
| Honesty | the **same 7 tests** also run against the **real C++ backend** (`E2E_BASE_URL`) | keeps the mock from drifting |

## 5. Folder and files

```
frontend/scripts/bundleCheck.mjs  bundleCheck.test.ts
frontend/e2e/lesson.spec.ts  mock-backend.mjs  README.md
frontend/playwright.config.ts
.github/workflows/frontend.yml   (+ Chromium install, e2e, report upload)
```

## 6. Complete code

In the repository. What the bundle check looks for:

| Rule | Example it catches |
| :--- | :--- |
| Provider keys | `AIza…` (Google), `sk-…`, `gsk_…` (Groq), `AKIA…`, `ghp_…`, `xox?-…`, `-----BEGIN … PRIVATE KEY-----` |
| Backend names | `GEMINI_API_KEY`, `GROQ_API_KEY`, …, `PODCLASS_LOCAL_LLM_URL`, `PODCLASS_BACKEND` |
| Private addresses | `127.0.0.1`, `192.168.x.x`, `10.x.x.x`, `172.16–31.x.x`, `localhost:3000` |
| Source maps | any `*.map` file |

It never prints a whole secret (first 6 characters + `…`).

## 7. Important code explained

- **A safety net, not a proof.** The real rule is "keys live only in backend environment variables". The check catches the usual accident (someone pastes a key or a dev URL into the code) and **fails the build**. Its own tests build fake keys at run time so the test file is not itself a finding.
- **The proxy is the reason no backend address is in the bundle.** The browser calls `/api/...` on its own origin; only `vite.config.ts` (never shipped) knows the backend address.
- **Tests that prove the layout:** no sideways scrolling at 360 and 1440 px on both pages; every button, select and textarea at least 44 px tall; scrolled to the bottom, the fixed player does not cover the last card. (My first version of that last test failed: it measured after a *minimal* scroll, which leaves the card behind the bar. The test was wrong, the page was right: the fix was to scroll to the very bottom, as a user does.)
- **Accessibility scans** run in light and dark colour schemes, on the input page and a lesson page in the *playing* state. They found **no violations**.
- **Stop test is deliberately lenient:** it accepts "Stopped" or "Lesson ready", because a fast server may finish before the click. It proves the button works, not the timing.
- **Mock vs real:** the mock's parts are exactly 2 s; the real voice's are 2.4–3.1 s, so the test asserts patterns (`0:0N of 0:0N`), not exact times.

## 8. Run it

```powershell
cd frontend
npm ci
npm run build                      # also runs the bundle check
npx playwright install chromium    # once
npm run test:e2e                   # mock backend + preview of the build
```

Against the real backend: see `frontend/e2e/README.md`.

## 9. Expected output

```text
Bundle check passed: 3 text files in dist contain no key patterns, backend variable names or private addresses.
  ✓ the whole journey › paste notes, watch parts appear, listen, reload and continue
  ✓ Stop cancels a lesson that is still being made
  ✓ a lesson id that does not exist says so
  ✓ layout: phone 360 px / desktop 1440 px
  ✓ accessibility scan (light) / (dark)
  7 passed
```

**What was actually run (Linux sandbox):** typecheck; 129 unit tests; build with the bundle check (clean); the planted-key experiment (a fake Google key and `127.0.0.1` added to a copy of `dist/`) → check **failed with exit 1** as intended; **7/7 Playwright tests against the mock backend and 7/7 against the real C++ backend with the real Kokoro voice** (journey 13.9 s, axe light and dark clean). **Not run:** Windows and Firefox/WebKit locally (CI runs Windows + Linux Chromium), a real LLM (lesson text was scripted), a screen reader, real hearing of the audio.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| `Executable doesn't exist` | run `npx playwright install chromium` (Linux CI: `--with-deps`) |
| Bundle check fails on a new dependency | read the finding; if it is a harmless string, narrow the rule in `bundleCheck.mjs` and add a test |
| E2E cannot reach the app | `npm run build` first; ports 4173 and 18181 must be free |
| Two versions of `playwright-core` break types | both are pinned to 1.63.0 |
| Bundle warning "chunk larger than 500 kB" | KaTeX; lazy-loading it is a possible later optimisation (not needed for correctness) |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `bundleCheck.test.ts` (6) | each rule, look-alikes pass, secrets are truncated, nested files and `.map` are found, binary fonts are skipped |
| `lesson.spec.ts` journey | parts appear, equation typeset, no autoplay, Listen, auto-advance, highlight, pause, **reload → Continue → resume**, recent list, no console errors |
| `lesson.spec.ts` layout ×2, axe ×2 | no sideways scroll, tap targets, bar does not hide content, zero accessibility violations in both colour schemes |

## 12. How it connects to the next module

**Task 6:** the Phase 4 review and sign-off: acceptance criteria against `PROJECT_PLAN.md`, honest list of what is not verified, your checklist (run it, listen with your own ears on phone and desktop), and the gate for Phase 5 (Photo-to-Notes).

## 13. GitHub workflow

Commit: `test(phase-4): bundle leak check, real-browser end-to-end test, layout and accessibility checks`; the `frontend` workflow now builds, runs the check and the end-to-end test on Windows and Linux.

---

### Interview questions

1. *How do you make sure no secret ships to the browser?* → Keys exist only in the backend environment; the app calls its own origin; a build-time scan fails on key patterns, backend variable names, private addresses and source maps.
2. *Why test the production build instead of the dev server?* → It is what users run (minified, different module loading, no dev proxy behaviour).
3. *How do you stop a mock backend from lying?* → Run the same tests against the real backend as well.
4. *What does an automated accessibility scan not prove?* → Only the machine-detectable part (names, contrast, roles); keyboard flow and screen-reader experience still need a human.
