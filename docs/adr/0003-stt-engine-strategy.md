# ADR 0003 — Speech-to-Text Engine Strategy

- **Status:** Accepted
- **Date:** 2026-12-03
- **Phase:** 0, Task 6
- **Details:** [TECHNOLOGY_COMPARISON.md §3](../../TECHNOLOGY_COMPARISON.md#3-speech-to-text-stt)

## Context

Students ask short spoken questions (3–20 s) in English, Hindi or code-switched Hinglish, often containing technical terms. We need free STT callable from the C++ backend, an offline/private path, and voice activity detection for "speak to interrupt". Whisper models are MIT-licensed and multilingual. Groq hosts Whisper large-v3 / large-v3-turbo on its free plan (listed: 20 RPM, 2K requests/day, 28.8K audio-seconds/day). sherpa-onnx, already chosen for TTS (ADR 0002), also runs Whisper models and Silero VAD. The browser `SpeechRecognition` API is not Baseline, and some browsers send audio to an online service by default.

## Decision

1. All server STT goes behind `ISTTEngine` with a fallback chain.
2. **Default:** Groq `whisper-large-v3-turbo`, reusing the Groq key from ADR 0001.
3. **Offline / Private mode:** sherpa-onnx running a multilingual Whisper model (start with `small`).
4. **VAD:** Silero VAD via sherpa-onnx.
5. **Optional live captions:** browser `SpeechRecognition` with `processLocally = true`, for display only.
6. **Contingency:** whisper.cpp if sherpa-onnx's Whisper path is too slow on CPU.
7. **Future:** IndicConformer service if Hindi accuracy fails the Phase 7 test.

## Consequences

- **Positive:** One native speech library (sherpa-onnx) for TTS, STT and VAD. Best free accuracy online; works offline. Transcripts are always editable, so recognition errors don't silently become wrong questions.
- **Negative:** The default path sends voice to a cloud provider, so Private mode and a clear recording indicator are required. Local CPU transcription with larger models may be slow.
- **Follow-up:** Phase 7 benchmark: WER per language, technical-term accuracy, latency.
