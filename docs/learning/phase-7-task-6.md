# Phase 7, Task 6 — Word Error Rate and Review

1. **Concept.** Word error rate (WER) = (substitutions + deletions + insertions) ÷ words in the correct text. It turns "the microphone seems okay" into a number that can be compared later (a bigger model, a different language).
2. **Architecture.** Fixed question list → synthetic speech by our own voices (and 2 human clips) → running server's `/api/v1/stt` → edit-distance WER per condition.
3. **Workflow.** `make_synthetic.py` → start the server with a Whisper model → `measure_wer.py` → read the table and the individual mistakes.
4. **Technology.** Python (standard library only); a word-level Levenshtein distance; fixed random seed for the noise.
5. **Files.** `docs/stt-sample/{questions.tsv, human.tsv, make_synthetic.py, measure_wer.py, RESULTS.md, results-whisper-tiny-en.json}`, `docs/PHASE_7_REVIEW.md`.
6. **Code.** `edits()` is the classic dynamic-programming edit distance on word lists.
7. **Key ideas.** Report the raw number *and* its weaknesses (tiny set, synthetic voices are easy, numerals and spelling variants count as errors). Look at the errors, not only the percentage: the dropped "Ohm's" matters more than 4 %.
8. **Run.** See the header of each script.
9. **Expected.** About 4–5 % on clean English with `tiny.en`, about 12 % with 10 dB noise.
10. **Debug.** Connection refused → server not running or no `PODCLASS_STT_MODEL_DIR`; HTTP 400 "must be 16000 Hz" → a clip was not resampled.
11. **Test.** The measurement is the test; the tools themselves are small scripts.
12. **Next.** Phase 8: multi-host podcast studio.
13. **GitHub.** "Phase 7 Task 6: word error rate and review".
