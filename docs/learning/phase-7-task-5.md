# Phase 7, Task 5 — Spoken Questions (Speech-to-Text)

1. **Concept.** A student can speak a question instead of typing it. The words are shown, can be edited, and are only asked when the student presses Ask — a recognition mistake never becomes a wrong question silently.
2. **Architecture.** Browser: microphone → `useRecorder` (collects samples, converts to 16 kHz) → WAV blob → `POST /api/v1/stt`. Server: `decode_speech_wav` → `ISTTEngine` → text. `SpeakButton` sits in the tutor panel.
3. **Workflow.** press Speak → permission → "Recording" indicator → Stop → "Reading your words…" → text appears in the question box → edit → Ask.
4. **Technology.** Web Audio (`AudioContext`, `ScriptProcessorNode`), a hand-written WAV encoder, sherpa-onnx offline Whisper (tiny.en for the test).
5. **Files.** `providers/stt_engine.hpp`, `providers/sherpa/sherpa_stt_engine.*`, `audio/wav_reader.*`, `api/stt_routes.*`; `src/voice/{wav.ts,useRecorder.ts,SpeakButton.tsx}`; tests `stt_test.cpp`, `wav.test.ts`, `SpeakButton.test.tsx`, e2e journey.
6. **Code.** See files.
7. **Key ideas.** Encoding in the browser means the server needs no Opus/WebM decoder — one strict input format is easier to secure. The microphone is always released (stop, cancel, leave page, error). A recording of silence or under 0.4 s is caught before any upload. The transcript is data for a text box, never a command. Chromium's fake microphone lets the whole recording path run in an automated test.
8. **Run.** Set `PODCLASS_STT_MODEL_DIR` to an unpacked sherpa-onnx Whisper folder, start the server (it prints "Listening: speech-to-text on …"), open a lesson, interrupt, press Speak.
9. **Expected.** Real speech → correct sentence in about a second on a laptop CPU.
10. **Debug.** No microphone button → server has no STT model or the language is not supported (English-only model on a Hindi lesson); "microphone is blocked" → browser permission; "We heard nothing" → wrong input device; 400 "must be 16000 Hz" → a client sent another format.
11. **Test.** `./podclass_unit_tests --gtest_filter='WavReader*:SttRoutes*'`; `npx vitest run src/voice`; `npx playwright test -g "speak a question"`.
12. **Next.** Task 6 measures word error rate on a fixed set and closes Phase 7 with a review.
13. **GitHub.** "Phase 7 Task 5: spoken questions".
