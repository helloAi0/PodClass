# Phase 0, Task 6 — Choosing the Speech-to-Text Engine

Study notes in the 13-step teaching format.

---

## 1. The concept — "How does speech recognition fit into a tutor?"

Speech-to-text (STT, also called ASR, automatic speech recognition) turns the student's spoken question into text that the LLM can answer. Three ideas matter:

- **WER (word error rate)** = (substitutions + deletions + insertions) ÷ words spoken. Lower is better.
- **VAD (voice activity detection)** finds where speech starts and stops. It's needed to know when a question has ended, and to trim silence, which can make Whisper "hallucinate" words.
- **Streaming vs offline.** Streaming models give words while you speak. Offline models transcribe a finished clip. For short questions, offline on a finished clip is simpler and more accurate.

## 2. The architecture result

```text
ISTTEngine (interface)
├── GroqWhisperSTT     → default, online, whisper-large-v3-turbo
├── SherpaOnnxSTT      → offline / private, local Whisper model
└── FallbackSTT        → tries engines in order
Silero VAD (sherpa-onnx) → trims silence, detects end of speech
Client only: browser SpeechRecognition → optional live captions
```

## 3. The workflow

Student speaks → client pauses the lesson (speak-to-interrupt) → audio clip is uploaded → VAD trims silence → STT produces a transcript → the student sees an **editable** transcript → the confirmed text goes into the Interrupt → Ask flow.

## 4. What the research found (official pages, 3 Dec 2026)

| Engine | Finding |
| :--- | :--- |
| Whisper | Code and weights MIT; sizes 39M–1550M; turbo 809M, ~8× faster than large, no translation |
| whisper.cpp | MIT, C API, Windows MSVC / Android / iOS; memory: small ~852 MB, medium ~2.1 GB; Silero VAD support |
| sherpa-onnx | Runs Whisper, Zipformer, Paraformer, SenseVoice, Moonshine… plus Silero VAD |
| Groq Whisper | large-v3 WER 10.3 %, turbo WER 12 %; free limits listed as 20 RPM, 2K RPD, 28.8K audio-seconds/day; 25 MB file limit |
| Browser SpeechRecognition | Not Baseline; some browsers send audio to an online service; `processLocally = true` forces on-device |
| IndicConformer | MIT, 22 Indian languages, Hindi WER 13.2; PyTorch, gated download |

## 5–6. Files created

```text
TECHNOLOGY_COMPARISON.md              # §3 STT added
docs/adr/0003-stt-engine-strategy.md  # decision record
docs/learning/phase-0-task-6.md       # these notes
```

## 7. Important ideas explained

- **Reusing one library.** sherpa-onnx now covers TTS, STT and VAD. Fewer native dependencies means simpler Windows/Android/iOS builds.
- **An editable transcript is a safety net.** STT will make mistakes, especially with Hinglish. Letting the student fix the text before sending keeps a mis-hearing from becoming a wrong answer.
- **WER figures aren't directly comparable** across vendors, because they use different test sets. That's why we run our own benchmark.
- **Privacy by default.** The mic only records when the button is active, raw audio is deleted after transcription, and Private mode stays local.

## 8–9. Running it

Nothing to run yet. In Phase 7: record a clip in the browser, `POST` it to the backend, and see the transcript.

## 10. Common problems (to expect in Phase 7)

- **Empty or invented text on silent clips** → VAD rejects clips with no speech.
- **Browser records WebM/Opus** → Groq accepts `webm`/`ogg`; the local engine needs decoding to 16 kHz mono PCM.
- **`service-not-allowed` error in the browser** → on-device language pack not installed; hide live captions.

## 11. Testing

Facts linked to official sources with the check date. All 3 diagrams in `TECHNOLOGY_COMPARISON.md` render with `mmdc`. Benchmark plan: 30 questions × 3 languages, with WER and latency pass bars.

## 12. What comes next

**Phase 0, Task 7:** OCR for photos of printed and handwritten notes, including maths, for Module E.

## 13. Git workflow

Commit: `docs(phase-0): compare STT engines and record STT strategy ADR`.

---

### Likely interview questions

- *How do voice questions work?* — Speak-to-interrupt pauses the lesson, VAD finds the end of speech, Groq Whisper (or local Whisper in Private mode) transcribes, and the student confirms an editable transcript before it's answered.
- *Why not just use the browser's speech recognition?* — It isn't available in every browser, may send audio to a third party, and can't be controlled server-side. We use it only for optional live captions.
- *What is WER?* — (Substitutions + deletions + insertions) ÷ words in the reference transcript.
- *How do you handle Hinglish?* — A multilingual Whisper model, a language hint, an editable transcript, and IndicConformer as an upgrade path if measurements fail.
