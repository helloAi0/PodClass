# Hindi sample: native-speaker rating protocol

Purpose: close the Phase 6 acceptance item "A native speaker rates a fixed 5-lesson sample *understandable* for Hindi". The rating is a human judgement; nothing here is rated by the assistant, and nobody has rated anything yet.

## Fixed sample
The five notes in `notes/` (physics, biology, physics, computing, economics). Do not change them between rounds; if you must, start a new round and say so in the log.

## Making the audio
Run `run-sample.sh` (or `run-sample.ps1`) with your own key and the Kokoro v1.0 + espeak-ng setup. Each lesson gives a JSON file and one WAV per segment. Record the commit hash and the voice used.

## Rater
One adult fluent Hindi speaker, not told which lessons are hard. Listening on normal speakers or headphones, once through, no pausing to re-read the text.

## Questions (per lesson, one answer each)
1. **Understandable?** Could you follow the explanation by listening alone? (Yes / Mostly / No)
2. **Pronunciation:** Any words clearly mispronounced? (list them; English terms count separately)
3. **Pace and naturalness:** 1 (robotic, tiring) to 5 (pleasant).
4. **Correctness:** Is anything said wrong or confusing in meaning? (note segment number)

## Pass rule (set before listening)
Understandable = "Yes" or "Mostly" for **at least 4 of the 5** lessons, with no lesson "No" because of the voice itself. Otherwise the criterion stays open and the notes decide the fix (another voice, slower speed, espeak-ng settings, or a different engine, see ADR 0007).

## Log (fill in)
| Date | Rater (initials) | Commit | Voice | L1 | L2 | L3 | L4 | L5 | Mispronounced words | Result |
|---|---|---|---|---|---|---|---|---|---|---|
| | | | | | | | | | | |

Also record that the Kokoro authors grade Hindi quality "C": a weak result is plausible and is reported as is.
