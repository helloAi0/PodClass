# Phase 2, Task 6 — End to End, Benchmark Harness and the Phase 2 Review

Study notes in the 13-step teaching format.

---

## 1. The concept — "Close the loop, then measure it"

Tasks 1–5 built the parts. Task 6 connects them (notes → lesson → audio files), writes a **manifest** that describes the result, and adds a **benchmark tool**, because "it works on my example" is not evidence. A benchmark repeats the same job and reports success rate, retries and latency. Then a **phase review** checks every acceptance criterion honestly.

## 2. The architecture

```mermaid
flowchart LR
    F["notes.txt"] --> EE["ExplanationEngine"] --> L["Lesson"]
    L --> RA["render_lesson_audio"] --> W["segment-NN-kind.wav"]
    L --> M["write_manifest"]
    W --> M --> MJ["manifest.json<br/>(lesson + audio_file + duration)"]
    F --> BM["run_benchmark x N"] --> REP["BenchmarkReport<br/>ok · attempts · ms · tokens"]
    EE --> BM
```

## 3. The workflow

`podclass-cli lesson samples\gradient-descent.txt --audio out`
1. Generate and validate the lesson (as in Task 3).
2. Voice each `spoken_text` into `out\segment-01-introduction.wav`, …
3. Write `out\manifest.json`. Phase 3's server and Phase 4's player will read exactly this file.

`podclass-cli bench samples\*.txt --runs 5`
1. Run each file 5 times, **one at a time** (parallel calls would measure the rate limiter, not the model).
2. Print each run, then: valid lessons, first-try count, median and p95 latency. `--json` gives machine-readable output.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| `std::chrono::steady_clock` | Time each run | Monotonic: never jumps backwards when the system clock changes |
| Nearest-rank percentile | median / p95 | Simple, no interpolation; fine for small samples |
| nlohmann `json` | `manifest.json`, `--json` report | The same schema-shaped JSON the HTTP API will return |
| Fakes + local server | Test the whole chain offline | An integration test runs fake Gemini → engine → fake TTS → files |

## 5. Folder and files

```text
backend/src/services/lesson_audio.{hpp,cpp}        # + write_manifest
backend/src/services/lesson_benchmark.{hpp,cpp}    # run_benchmark, summarise, to_json
backend/src/cli/main.cpp                           # + bench, lesson --audio writes the manifest
backend/samples/gradient-descent.txt               # the acceptance-criteria sample
backend/tests/unit/lesson_benchmark_test.cpp, lesson_audio_test.cpp (+manifest)
backend/tests/integration/https_client_test.cpp    # + NotesToAudioEndToEnd
docs/PHASE_2_REVIEW.md
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) A cancelled run is not a measurement**

```cpp
if (result.error().code == ErrorCode::Cancelled) break;   // do not record it as a failure
```

Pressing Ctrl+C should not lower the success rate.

**b) First-try rate is its own number.** `attempts == 1` counts runs where the model needed no repair. A model with 100% eventual success but 60% first-try is slower and twice as expensive on a free quota.

**c) Manifest = lesson JSON + audio info.** `to_json(lesson)` is reused, then each segment gets `audio_file` and `duration_seconds`. One shape for the CLI, the server and the player.

**d) Sequential on purpose.** Free tiers allow only a few requests per minute (Groq docs: 30 RPM). Parallel benchmarking would mostly measure `429` errors.

**e) The review lists what is *not* verified.** Honest review is part of "zero unverified claims": see `docs/PHASE_2_REVIEW.md` §5.

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev                                              # 145 tests, no keys needed
.\build\dev\podclass-cli.exe lesson samples\gradient-descent.txt --audio out   # needs keys + speech build
.\build\dev\podclass-cli.exe bench samples\newtons-second-law.txt samples\gradient-descent.txt --runs 3
```

## 9. Expected output

```text
samples\gradient-descent.txt  ok  attempts=1  4120 ms  690 out tokens  gemini-3.5-flash
...
5/6 valid lessons, 4 on the first try; median 4300 ms, p95 6900 ms
```

(Illustrative shape only; no real numbers exist yet.)

**What was actually run:** 145/145 tests (136 unit + 9 integration) with GCC and ASan/UBSan, including the notes-to-audio integration test. The benchmark logic is tested with fakes only; **no live benchmark was run**.

## 10. Common problems

| Message | Meaning / fix |
| :--- | :--- |
| `bench` shows many `rate_limited` | Free-tier limit; lower `--runs`, or wait a minute |
| `this build has no speech engine` with `--audio` | Build with `-DPODCLASS_WITH_SHERPA=ON` (Task 5 §8) |
| `audio and lesson segment counts differ` | A bug in the caller: audio must come from the same lesson |
| Hindi `--audio` fails | Expected until Phase 6 |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `Benchmark.CountsSuccessesFirstTryAndErrors` | Counts, repair detection, error codes, token sums |
| `Benchmark.CancelledRunIsNotMeasuredAndStopsTheLoop` | Interrupt handling |
| `Benchmark.SummaryPercentilesUseNearestRank` | Median/p95 maths |
| `LessonAudio.ManifestListsEverySegmentWithItsAudioFile` | Manifest content |
| `NotesToAudioEndToEnd.*` | Gemini over a real socket → lesson → WAVs → manifest |

## 12. How it connects to the next module

**Phase 3** wraps this pipeline in an HTTP server: `POST /lessons` starts a job, `GET /lessons/{id}/events` streams each finished segment over SSE (server-sent events), and the audio files are served from the same folder layout. The `CancellableJob` and the manifest from Phases 1–2 are reused directly.

## 13. GitHub workflow

Commit: `feat(phase-2): end-to-end audio manifest, bench command, Phase 2 review`; tag `v0.2.0` after your live checklist.

---

### Interview questions

1. *How do you know your LLM pipeline is reliable?* → A benchmark: repeated runs on several inputs, reporting success rate, first-try rate and latency percentiles, run sequentially to respect rate limits.
2. *Why `steady_clock` for timing?* → It never goes backwards; `system_clock` can jump.
3. *Median vs mean latency?* → One slow retry skews the mean; median and p95 describe typical and worst-case.
4. *What is an integration test here?* → Real HTTP client and real files, with only the remote model faked.
5. *Why a manifest?* → One file lets any client (server, player, tests) discover segments, text and audio without guessing file names.
