# Phase 2, Task 5 — Text-to-Speech: `ITTSEngine`, WAV and the sherpa-onnx Spike

Study notes in the 13-step teaching format.

---

## 1. The concept — "Give the lesson a voice, behind an interface"

A lesson segment has `display_text` (shown) and `spoken_text` (plain words). This task turns every `spoken_text` into a **WAV file**. Following the same rule as the LLM, tutor code talks to an interface, **`ITTSEngine`**; the real engine (sherpa-onnx running the Kokoro model) is one adapter, and a fake engine lets the tests run with no model.

It is also a **spike**: a time-boxed experiment to answer "does this engine really work on our stack?" (Gates G2/G3).

## 2. The architecture

```mermaid
flowchart LR
    L["Lesson<br/>(validated)"] --> R["render_lesson_audio()"]
    R -- "spoken_text only" --> I["ITTSEngine"]
    I --> S["SherpaTtsEngine<br/>Kokoro-82M, CPU"]
    I -.-> F["FakeTtsEngine<br/>(tests)"]
    S --> C["AudioClip<br/>float samples + rate"]
    F --> C
    C --> W["write_wav_file()<br/>PCM16, .part then rename"]
    W --> O["segment-01-introduction.wav<br/>segment-02-intuition.wav ..."]
    SIG["Ctrl+C / interrupt"] -. "stop_token" .-> S
```

## 3. The workflow — `podclass-cli speak "..." --out hello.wav`

1. Read `PODCLASS_TTS_MODEL_DIR` (and `PODCLASS_TTS_LEXICON`) from the environment/`.env`.
2. Check `model.onnx`, `voices.bin`, `tokens.txt` and the lexicon exist. If not, say which file is missing.
3. Load the model (once), then generate in a cancellable job.
4. sherpa-onnx calls our progress callback after each chunk; returning `0` stops it.
5. Convert float samples to 16-bit integers (clamped) and write the WAV atomically.

`podclass-cli lesson notes.txt --audio out\` does this for every segment after the lesson is generated.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| **sherpa-onnx 2.0.3** (C API, prebuilt) | Runs TTS/STT models with ONNX Runtime | A C API is ABI-stable and easy to wrap from C++ |
| **Kokoro-82M** (`kokoro-en-v0_19`, Apache-2.0) | English voice, 11 speakers, 24 kHz | Small enough for CPU; ~0.5× real time here |
| **WAV / PCM16** | Container for the spike | 44-byte header + little-endian samples; the browser format is decided in Phase 3 (G6) |
| **RAII deleters** (`unique_ptr<T, Deleter>`) | Free C handles | A C library's `Destroy` call becomes automatic |
| **`std::mutex`** | One generation at a time | The C API does not promise thread safety |
| **CMake option + `#ifdef`** | Optional heavy dependency | Default build needs no 300 MB model; CI stays green |

## 5. Folder and files

```text
backend/src/audio/audio_clip.hpp, wav_writer.{hpp,cpp}
backend/src/providers/tts_engine.hpp                # ITTSEngine, TtsRequest
backend/src/providers/sherpa/sherpa_tts_engine.{hpp,cpp}   # only file including the C header
backend/src/services/lesson_audio.{hpp,cpp}         # one WAV per segment
backend/src/config/settings.*                       # + PODCLASS_TTS_MODEL_DIR, PODCLASS_TTS_LEXICON
backend/src/cli/main.cpp                            # + speak, lesson --audio
backend/tests/fakes/fake_tts_engine.hpp
backend/tests/unit/wav_writer_test.cpp, lesson_audio_test.cpp
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) Cancellation through a callback**

```cpp
int32_t progress_callback(const float*, int32_t, float, void* arg) {
    return static_cast<const std::stop_token*>(arg)->stop_requested() ? 0 : 1;
}
```

The C library knows nothing about `std::stop_token`, so we pass a pointer through its `void* arg` and return `0` to stop. We tested it: a long text with Ctrl+C returned `cancelled`.

**b) A C handle owned safely**

```cpp
struct TtsDeleter { void operator()(const SherpaOnnxOfflineTts* p) const noexcept { SherpaOnnxDestroyOfflineTts(p); } };
std::unique_ptr<const SherpaOnnxOfflineTts, TtsDeleter> tts(SherpaOnnxCreateOfflineTts(&c));
```

No leak on any early return. The generated audio has its own deleter.

**c) Writing a WAV by hand, byte-order safe**

```cpp
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) { for (int s = 0; s < 32; s += 8) out.push_back((v >> s) & 0xFF); }
```

WAV is little-endian. Writing byte by byte is correct on any CPU. Samples: `clamp(x, -1, 1) * 32767`; NaN becomes silence, so a bad model output can never produce a loud click.

**d) Atomic file write.** Write `x.wav.part`, then `rename`. A crash never leaves a truncated file that looks like a finished segment.

**e) Only `spoken_text` is voiced.** The test `SpeaksOnlySpokenText` checks `$$F = m a$$` never reaches the engine.

**f) Failing early with a clear message.** The adapter checks each model file and names the missing one, instead of letting the library print an obscure error.

## 8. Run it

Without speech (always works): `cmake --preset dev && cmake --build --preset dev && ctest --preset dev`.

With speech on Windows (PowerShell). Download these in a browser or with `curl.exe -L`:

- `https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.3/sherpa-onnx-v2.0.3-win-x64-shared-MD-Release.tar.bz2`
- `https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/kokoro-en-v0_19.tar.bz2` (about 320 MB)
- `https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/lexicon-en-us.txt`

```powershell
tar xf sherpa-onnx-v2.0.3-win-x64-shared-MD-Release.tar.bz2     # Windows 11 includes tar
tar xf kokoro-en-v0_19.tar.bz2
cd backend
cmake --preset dev -DPODCLASS_WITH_SHERPA=ON -DSHERPA_ONNX_ROOT=C:\tools\sherpa-onnx-v2.0.3-win-x64-shared-MD-Release
cmake --build --preset dev
$env:PATH += ";C:\tools\sherpa-onnx-v2.0.3-win-x64-shared-MD-Release\lib"   # so the DLLs are found
$env:PODCLASS_TTS_MODEL_DIR = "C:\models\kokoro-en-v0_19"
$env:PODCLASS_TTS_LEXICON  = "C:\models\lexicon-en-us.txt"
.\build\dev\podclass-cli.exe speak "Force equals mass times acceleration." --out hello.wav --speaker 1
```

Open `hello.wav` in any player. **Windows is untested by me** (see §9); on Linux, `LD_LIBRARY_PATH` plays the role of `PATH`.

## 9. Expected output

```text
Speaking with sherpa-onnx/kokoro (Ctrl+C to cancel)...
Wrote hello.wav (4.94625 s, 24000 Hz)
[synthesis 2350 ms]
```

**What was actually run (Linux x64, sandbox):**
- 139/139 tests (131 unit + 8 integration), with and without the sherpa option; ASan + UBSan clean.
- Real synthesis with the prebuilt v2.0.3 library and Kokoro v0_19: a mono 24 kHz WAV, 4.9 s long, RMS 0.056 / peak 0.41 (so not silent).
- Ctrl+C mid-synthesis → `cancelled`, exit 4. Hindi request → clear `invalid_argument`. Missing model folder → names the missing file.

**Not verified:** how the voice *sounds* (I can't listen: please play `hello.wav` and tell me), and the Windows build.

## 10. Common problems

| Message | Meaning / fix |
| :--- | :--- |
| `this build has no speech engine` | Built without `-DPODCLASS_WITH_SHERPA=ON` |
| `speech model file not found: ...model.onnx` | Wrong `PODCLASS_TTS_MODEL_DIR`; point at the folder that holds `model.onnx` |
| `no lexicon: download lexicon-en-us.txt ...` | sherpa-onnx 2.x needs it for Kokoro (we found out the hard way: it logs "No lexicon available") |
| `The code execution cannot proceed because sherpa-onnx-c-api.dll was not found` | Add the prebuilt's `lib` folder to `PATH` |
| `no installed voice for language 'hi'` | Expected: Hindi arrives with Piper in Phase 6 |
| `speaker_id must be 0..10` | `kokoro-en-v0_19` has 11 voices |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `WavWriter.HeaderIsCorrectCanonical44Bytes` | Every header field |
| `WavWriter.SamplesAreScaledClampedAndNanIsSilence` | Safe conversion |
| `WavWriter.WritesFileCreatingFoldersAndLeavesNoPartFile` | Atomic write |
| `LessonAudio.WritesOneNamedWavPerSegmentAndSpeaksOnlySpokenText` | File names, voice options, LaTeX never spoken |
| `LessonAudio.StopsAtFirstEngineError`, `CancelledTokenSynthesisesNothing` | Failure and interrupt |

## 12. How it connects to the next module

**Task 6** joins everything: notes → lesson (Gemini→Groq fallback) → audio per segment, with timings printed; the LLM benchmark for Gate G5; and the **Phase 2 review**. Phase 3 then puts this behind an HTTP server and streams segments to the browser.

## 13. GitHub workflow

Commit: `feat(phase-2): ITTSEngine, WAV writer, sherpa-onnx/Kokoro adapter, podclass-cli speak`, pushed to `main`.

---

### Interview questions

1. *Why an `ITTSEngine` interface?* → Swap engines (Kokoro, Piper, Gemini TTS) without touching tutor code; tests use a fake with no model.
2. *How do you cancel a C library that doesn't know C++?* → Pass the stop token through its `void*` callback argument and return the "stop" value.
3. *Why not trust the library's docs about espeak-ng?* → The header said `data_dir` is ignored in 2.x; running it proved the lexicon is what's needed. A spike exists to replace assumptions with measurements.
4. *Why is the heavy dependency optional?* → A 300 MB model must not break everyone's build or CI.
5. *Why write WAV to a `.part` file and rename?* → Readers never see a half-written file.
6. *What does RTF (real-time factor) mean?* → Synthesis time ÷ audio duration; here ≈0.5, fast enough to generate the next segment while the current one plays.
