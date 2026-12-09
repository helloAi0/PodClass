# Phase 5, Task 6 — Review and Sign-off

## 1. Concept
Check every Phase 5 promise against evidence; say plainly what is half-proven.
## 2. Architecture
No code. Reads `PROJECT_PLAN.md`, tests, CI, `docs/PHASE_5_REVIEW.md`.
## 3. Workflow
List criteria → find proof → ✅ only with evidence → list deviations and the unverified → user checklist → update status.
## 4. Technology
Markdown, `gcov` for domain coverage, CI history.
## 5. Files
`docs/PHASE_5_REVIEW.md`, `PROJECT_PLAN.md` ticks, `PROJECT_STATUS.md`, `CHANGELOG.md`.
## 6. Complete code
None.
## 7. Important points explained
- **"Answer references the segment" is only half proven.** We can prove the *prompt* carries the segment; only a real model proves it *uses* it. The review marks ⚠️, not ✅.
- **Deviations are listed, not hidden:** polling instead of an SSE event, bounded history instead of a model-written summary.
- **Coverage measured, not guessed:** `--coverage` build, unit tests only, domain `.cpp` files: 94.5 %.
## 8. Run
`cmake -B build-cov -DCMAKE_CXX_FLAGS=--coverage …; run unit tests; gcov -n -o <dir> src/domain/x.cpp`
## 9. Expected output
tutor_state.cpp ≈ 98 %, lesson.cpp ≈ 90 %, error.cpp ≈ 70 %.
## 10. Debug common problems
gcov shows nothing: pass the `.gcda` path with `-o` and the real source path.
## 11. Test
The suites in the review §4.
## 12. Connection to next module
Phase 6 adds Hindi/English bilingual explanation and voices (Module C); the tutor will need the language per answer.
## 13. GitHub workflow
Commit `Phase 5 Task 6: review and sign-off` on `main`; CI.
