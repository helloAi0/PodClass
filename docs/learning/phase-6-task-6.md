# Phase 6, Task 6 — Hindi Sample and Rating Protocol

1. **Concept.** Machine checks cannot say whether Hindi audio is understandable; only a native listener can. We fix the sample and the pass rule first, so the result cannot be bent afterwards.
2. **Architecture.** Notes → `podclass-cli lesson --language hi --audio` → JSON + WAV → human rating → log.
3. **Workflow.** Run script, hand the WAVs to the rater, fill the log table.
4. **Technology.** Bash/PowerShell wrappers around the existing CLI.
5. **Files.** `docs/hindi-sample/{notes/*.txt, run-sample.sh, run-sample.ps1, RATING_PROTOCOL.md}`.
6. **Code.** A loop over the five notes files.
7. **Key idea.** Pass rule decided before listening: 4 of 5 lessons understandable.
8. **Run.** `./run-sample.sh <cli> <.env> out`.
9. **Expected.** Five JSON files and per-segment WAVs; then the rater's table.
10. **Debug.** "needs the 54-voice package" → install Kokoro v1.0 multi-language; no audio → build with sherpa; espeak missing → set `PODCLASS_ESPEAK_PATH`.
11. **Test.** The rating itself; not automatable.
12. **Next.** Task 7: Phase 6 review.
13. **GitHub.** Commit "Phase 6 Task 6: Hindi sample and rating protocol".
