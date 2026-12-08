# Phase 4, Task 6 — Review and Sign-off

## 1. Concept
A phase is not done when the code is written; it is done when each promise made in the plan has **evidence**, and what has *not* been verified is written down. This task checks Phase 4's six acceptance criteria one by one.

## 2. Architecture
No new code. The review reads: `PROJECT_PLAN.md` (the promises), the tests and CI runs (the evidence), `docs/PHASE_4_REVIEW.md` (the verdict).

## 3. Workflow
List criteria → find the test or run that proves each → mark ✅ only with evidence, with caveats → list the unverified → write the user's checklist → update status files.

## 4. Technology
Markdown, CI history (`gh api …/actions/runs`), the existing test suites.

## 5. Files
`docs/PHASE_4_REVIEW.md`, ticks in `PROJECT_PLAN.md`, `PROJECT_STATUS.md`, `CHANGELOG.md`, `README.md`.

## 6. Complete code
None. The deliverable is the review document.

## 7. Important points explained
- **"First audio starts automatically" is partly the browser's rule.** Autoplay is blocked until a user gesture, so the plan already said the first play is a click. We mark it ✅ with that caveat instead of pretending.
- **"Narration speaks equations in words" is split.** The browser displays KaTeX; the words come from the backend's `spoken_text`. Showing is verified, hearing is not.
- **Two of four bugs were found only in CI**, on a clean machine. That is why CI runs the real build and the e2e test.

## 8. Run
See the checklist in the review (§8).

## 9. Expected output
Everything green: 129 unit tests, bundle check passed, 7 e2e tests.

## 10. Common problems
Same as Tasks 1–5 (Playwright browser missing, port 4173/18181 busy, backend not running → the app shows "can't reach the server").

## 11. Test
The review *is* the test: each criterion points to a named test or run.

## 12. Next module
**Phase 5 — Real-time interactive tutor:** interrupt, ask a question, get an answer about the interrupted part, resume. Starts with the tutor state machine in C++.

## 13. GitHub
Commit `docs(phase-4): review and sign-off`. Tag `v0.4.0` only after your checklist.

## Interview questions
1. *How do you decide a phase is done?* → Acceptance criteria with evidence, an honest not-verified list, and CI green on the clean machines.
2. *Why is the first audio started by a click?* → Browser autoplay policy; after the first gesture the queue can continue.
3. *Why run the same e2e test on a mock and on the real backend?* → The mock keeps CI fast; the real run keeps the mock honest.
