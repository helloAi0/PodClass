# Phase 6, Task 2 — Hindi Speech Engine

## 1. Concept
The speech model only understands **phonemes** (sound symbols). For English the engine has a word list (lexicon). For Hindi it has none, so another program, **espeak-ng**, turns Devanagari into phonemes first. The server runs espeak-ng as a separate program and hands the result to the engine.

## 2. Architecture
```mermaid
flowchart LR
    T["Hindi spoken_text"] --> P["EspeakPhonemizer<br/>temp file → espeak-ng → IPA lines"] --> C["utf8_to_codepoints"] --> E["SherpaTtsEngine<br/>phoneme_codepoints, speaker 31"] --> W["WAV"]
    EN["English text"] --> E
```

## 3. Workflow
`LessonService` → `VoiceLibrary::default_for(language)` → `TtsRequest{speaker, speed}` → engine: English by lexicon, Hindi/Hinglish by phonemiser → clip → WAV. If espeak-ng is missing, `can_speak("hi")` is false, the lesson stays text-only.

## 4. Technology
sherpa-onnx 2.0.3 C API, Kokoro v1.0 multi-language (Apache-2.0), espeak-ng 1.51 (GPL-3.0, separate process), `popen` (`_popen` on Windows).

## 5. Files
`src/providers/phonemizer.{hpp,cpp}`, `src/providers/sherpa/sherpa_tts_engine.cpp`, `src/providers/tts_engine.hpp` (`can_speak`), `src/app/provider_factory.cpp`, `src/config/settings.*` (`PODCLASS_ESPEAK_PATH`), `tests/unit/phonemizer_test.cpp`.

## 6. Complete code
In the repository.

## 7. Important code explained
- **Text never reaches a shell:** the command line is fixed (`espeak-ng -v hi -q --ipa -f <our temp file>`); the student's text is written to the file. A test feeds `"; touch /tmp/pwned; …` and checks nothing ran. The program name is checked too (letters, digits, `- _ . / \ : +`, space).
- **`(en)` markers:** espeak-ng writes `(en)vˈəʊltɪdʒ(hi)` for an English word inside Hindi. We drop the markers and keep the English phonemes: so "current" inside Hindi is pronounced as English. Whether the voice does that *well* is for the listening test.
- **One array per sentence:** espeak-ng ends a line at "।"; each line becomes a sentence for the engine, which puts a short silence between sentences.
- **Model check:** the engine refuses a model that does not have 54 voices, so the library's speaker numbers can never point at the wrong voice.
- **Malformed UTF-8** becomes U+FFFD instead of being passed on.

## 8. Run
```powershell
# 1. install espeak-ng (Windows: its official installer; Linux: apt install espeak-ng)
# 2. download and unpack kokoro-multi-lang-v1_0 (350 MB) from the sherpa-onnx tts-models release
$env:PODCLASS_TTS_MODEL_DIR="C:\models\kokoro-multi-lang-v1_0"
.\podclass_server.exe     # prints "Speech: English and Hindi."
```

## 9. Expected output
`Speech: English and Hindi.`; `GET /api/v1/voices` shows `available: true` for all six voices; a Hindi lesson has `audio_url` on every segment.

## 10. Debug common problems
- "Speech: English only": espeak-ng not found → install it or set `PODCLASS_ESPEAK_PATH`.
- "the speech model has 11 voices…": the old kokoro-en-v0_19 folder is configured.
- Hindi lesson has no audio: check `/voices` `available`; check the server log for the engine error.
- Silence or garbled sounds: compare `espeak-ng -v hi -q --ipa "text"` output with `tokens.txt`.

## 11. Test
`podclass_unit_tests --gtest_filter='SplitIpa*:Utf8*:Espeak*:LessonService.Each*'`; the real-espeak test is skipped where espeak-ng is not installed. Real run: English and Hindi lessons through the real server.

## 12. Connection to next module
Task 3 lets a lesson choose its voice (request field, stored with the lesson, used by tutor answers) and adds a preview endpoint.

## 13. GitHub workflow
Commit `Phase 6 Task 2: Hindi speech engine` on `main`; CI compiles both platforms (the real-model run is local).
