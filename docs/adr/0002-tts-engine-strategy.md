# ADR 0002 — Text-to-Speech Engine Strategy

- **Status:** Accepted
- **Date:** 2026-12-03
- **Phase:** 0, Task 5
- **Details:** [TECHNOLOGY_COMPARISON.md §2](../../TECHNOLOGY_COMPARISON.md#2-text-to-speech-tts)

## Context

PodClass needs free TTS that is callable from C++ on Windows, produces cacheable audio files, offers several distinct original voices (personas and podcast hosts), runs on CPU, and supports Hindi. No single free engine is strong at all of these: Kokoro-82M is excellent for English, but its authors grade its Hindi "C". Indic Parler-TTS has strong Hindi but is a 0.9B-parameter PyTorch model with no C++ path. Open-source Piper and Kokoro rely on espeak-ng (GPL-3.0-or-later) for phonemization.

## Decision

1. All server TTS goes behind `ITTSEngine` with a fallback chain.
2. **Primary local runtime:** sherpa-onnx (Apache-2.0) through its C/C++ API.
3. **English voices:** Kokoro-82M (Apache-2.0).
4. **Hindi voices (local):** Piper `hi_IN` voice or Kokoro Hindi voices, picked by listening test.
5. **Optional online voice:** Gemini TTS (free-tier preview models; `hi-IN` GA; multi-speaker). It is opt-in because the free tier uses content to improve Google's products.
6. **Client fallback:** the browser Web Speech API.
7. Indic Parler-TTS is deferred as a possible separate Python service if Hindi fails the Phase 6 test.

## Consequences

- **Positive:** One native library (sherpa-onnx) serves Windows, Android and iOS, and also covers STT and VAD, so there are fewer dependencies. Works fully offline. Voices are configuration.
- **Negative:** Local Hindi quality may be mediocre. Binaries that include espeak-ng must follow GPL-3.0 terms when distributed; TTS stays server-side and the mobile apps do not include it.
- **Follow-up:** Listening test (MOS, real-time factor) in Phases 2 and 6. Every voice's model card goes into `LICENCE_INVENTORY.md` before use.
