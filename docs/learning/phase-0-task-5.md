# Phase 0, Task 5 — Choosing the Text-to-Speech Engine

Study notes in the 13-step teaching format.

---

## 1. The concept — "How does neural TTS work, and what matters when choosing one?"

Modern TTS works in two steps:

1. **Text → phonemes.** A *phonemizer* (often espeak-ng) converts "theta" into sound symbols.
2. **Phonemes → waveform.** A neural model such as VITS or Kokoro generates the audio.

When choosing an engine, five things matter: **licence**, **language coverage** (Hindi!), **speed on CPU**, **number of distinct voices**, and **how you call it from your language** (C++ here).

## 2. The architecture result

```text
ITTSEngine (interface)
├── SherpaOnnxTTS   → local: Kokoro (English) + Piper (Hindi), C/C++ API
├── GeminiTTS       → optional online: high-quality Hindi, multi-speaker
└── FallbackTTS     → tries engines in order
Client-side only: Browser Web Speech API (emergency fallback)
```

Key insight: **sherpa-onnx is a runtime, not a voice.** It runs many model families (Kokoro, Piper/VITS, Matcha), so we can swap voices without changing code. The same library also does speech-to-text and voice-activity detection, which we need in Task 6.

## 3. The workflow

Segment `spoken_text` + persona → `FallbackTTS` → sherpa-onnx synthesizes PCM → encoded and saved under a content hash → audio URL sent to the client over SSE.

## 4. What the research found (official pages, 3 Dec 2026)

| Engine | Finding |
| :--- | :--- |
| sherpa-onnx | Apache-2.0; C API + C++ wrapper; Windows, Android, iOS, WebAssembly; TTS + STT + VAD |
| Kokoro-82M | Apache-2.0; 54 voices, 8 languages; **Hindi graded C** by its authors (1–10 h of training data) |
| Piper voices | 35 languages including a `hi` folder (`hi_IN` voices); each voice has its own licence on its model card |
| piper1-gpl engine | GPL-3.0; embeds espeak-ng |
| Gemini TTS | `hi-IN` is GA, 30 voices, multi-speaker; preview TTS models free on the Gemini API free tier (data used to improve products) |
| Indic Parler-TTS | Apache-2.0, strong Hindi, 69 voices, but 0.9B params and Python/PyTorch only |
| **espeak-ng** | **GPL-3.0-or-later** — the hidden licence inside Piper and Kokoro |

## 5–6. Files created

```text
TECHNOLOGY_COMPARISON.md              # §2 TTS added
docs/adr/0002-tts-engine-strategy.md  # decision record
docs/learning/phase-0-task-5.md       # these notes
```

## 7. Important ideas explained

- **Transitive licences.** Kokoro is Apache-2.0, but its phonemizer espeak-ng is GPL. Always check the licences of your dependencies' dependencies.
- **GPL vs. AGPL.** GPL obligations apply when you *distribute* a binary. Running it on your own server is not distribution (AGPL would be different). So we keep TTS server-side and out of the mobile apps. *(An engineering reading, not legal advice.)*
- **Personas are our own names** mapped to licensed voices, never imitations of real people.
- **Devanagari for Hindi speech.** A Hindi voice reads Devanagari better than Roman-script Hinglish. So `spoken_text` can be Devanagari while `display_text` stays readable Hinglish.
- **Real-time factor (RTF)** = synthesis time ÷ audio duration. RTF < 0.5 means a 10-second clip takes under 5 seconds to make.

## 8–9. Running it

Nothing to run yet. In Phase 2 we download a Kokoro model, link sherpa-onnx through CMake, and synthesize the first segment to a WAV file.

## 10. Common problems (to expect in Phase 2)

- **Model files missing or in the wrong folder** → path errors at start-up. The `models/` manifest lists expected files; the weights are git-ignored.
- **Garbled numbers or symbols** → the LLM must spell out symbols in `spoken_text` ("alpha", "squared").
- **Hindi read with an English accent** → wrong voice, or Roman script sent to a Hindi voice.

## 11. Testing

Facts linked to official sources with the check date. Both class diagrams in `TECHNOLOGY_COMPARISON.md` render with `mmdc`. Listening-test plan (MOS, RTF) defined for Phases 2 and 6.

## 12. What comes next

**Phase 0, Task 6:** speech-to-text. sherpa-onnx is already a strong candidate because it bundles STT and VAD; we compare it with whisper.cpp and browser speech recognition.

## 13. Git workflow

Commit: `docs(phase-0): compare TTS engines and record TTS strategy ADR`.

---

### Likely interview questions

- *Which TTS did you use?* — sherpa-onnx as the local C++ runtime, with Kokoro voices for English and Piper voices for Hindi, Gemini TTS as an optional online high-quality voice, and browser speech as a last resort, all behind one interface.
- *Any licensing surprises?* — Yes: espeak-ng, used inside Piper and Kokoro, is GPL-3.0. We keep TTS on the server, where GPL distribution terms don't apply, and track it in the licence inventory.
- *How do you handle multiple podcast voices?* — Each host maps to a persona, and each persona maps to a model voice. Kokoro has many distinct voices; Gemini TTS supports multi-speaker output.
- *How do you measure voice quality?* — Mean opinion score from several listeners plus real-time factor on a normal laptop CPU, with pass bars defined in advance.
