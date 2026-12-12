# Podcast acceptance measurements (Phase 8, Task 6)

Run with `measure_podcast.py` against the real C++ server, **real Kokoro voices and real Whisper tiny.en**, on a CPU-only
sandbox. **The LLM was a fake that returned hand-written scripts** (`sample_scripts.py`), so this measures voicing,
length, streaming and editing, NOT the quality or length habits of a real model. English only; Hindi not measured.
Scripts were sized for 180 words per minute (the old constant).

| Hosts | Target | Turns | Words | Episode | Ratio | Words/min (with pauses) | Voicing speed | First / last turn event |
|---|---|---|---|---|---|---|---|---|
| 2 | 1 min | 7 | 180 | 52.4 s | 0.873 | 206.1 | 2.5x realtime | 2.8 s / 20.6 s |
| 3 | 1 min | 8 | 191 | 55.5 s | 0.926 | 206.4 | 2.6x | 2.7 s / 21.1 s |
| 3 | 3 min | 25 | 582 | 172.3 s | 0.957 | 202.7 | 2.6x | 2.4 s / 64.8 s |
| 2 | 5 min | 37 | 902 | 271.6 s | 0.905 | 199.3 | 2.5x | 2.7 s / 109.0 s |
| 3 | 5 min | 41 | 939 | 280.4 s | 0.935 | 200.9 | 2.3x | 3.1 s / 122.4 s |
| 3 | 10 min | 78 | 1789 | 544.5 s | 0.908 | 197.1 | 2.3x | 2.8 s / 235.8 s |

- **Length:** with 180 wpm, 2 of 6 episodes fell outside +-10% (0.873, 0.905 is borderline). Measured pace is 197-206 wpm,
  so the constant was set to 200. With 200 the same scripts would give ratios of about 0.97-1.02 (computed from the
  table, **not re-measured**).
- **Streaming:** turn events arrive while later turns are still being voiced (first event about 3 s; last event at the end).
- **Distinct voices (measured pitch, 1-min 3-host run):** presenter en-maya ~209 Hz, student en-eli ~164 Hz, expert
  en-daniel ~128 Hz. Spectral centroids 1632 / 832 / 1038 Hz. Separation is measurable; whether listeners find them
  easy to tell apart needs human listening (the student/expert pair is the closest).
- **Intelligibility:** Whisper tiny.en word error rate 5.6% (2 hosts) and 6.3% (3 hosts), per turn, 1-min cases.
- **Edit test (3 hosts, 1 min):** replacing one expert turn cleared the episode, re-voiced only that turn, changed the
  episode (55.5 s -> 52.4 s), and Whisper heard the new words ("zinc", "copper", "lemon").
- The gateway rate limit (429) is hit when fetching many turn files quickly; the tool waits and retries.
