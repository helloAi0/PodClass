# PodClass Technology Comparison

Evidence-based selection of AI and speech providers. Each section ends in a **decision** that fills a row of [ARCHITECTURE.md §12](ARCHITECTURE.md#12-decisions-deferred-to-later-tasks).

**Rules used in this document**

- Official documentation beats blog posts. When a third-party source disagreed with an official page, the official page was used and the disagreement noted.
- Free-tier limits change often. Every figure carries the date it was checked; re-check before relying on it.
- "Verified" means read on an official page on the date shown. "To measure" means we will benchmark it ourselves in the phase named.

| Section | Status |
| :--- | :--- |
| [1. Large Language Models (LLM)](#1-large-language-models-llm) | ✅ Phase 0, Task 4 |
| [2. Text-to-Speech (TTS)](#2-text-to-speech-tts) | ✅ Phase 0, Task 5 |
| [3. Speech-to-Text (STT)](#3-speech-to-text-stt) | ✅ Phase 0, Task 6 |
| [4. OCR & Handwriting / Math](#4-ocr--handwriting--math-recognition) | ✅ Phase 0, Task 7 |

---

## 1. Large Language Models (LLM)

*Checked: 3 December 2026.*

### 1.1 What PodClass needs from an LLM

| # | Requirement | Why | Weight |
| :--- | :--- | :--- | :--- |
| L1 | **Free to use** with no expiring trial | Free-first project principle | Must |
| L2 | **Structured JSON output** (schema-constrained) | Lesson contract in ARCHITECTURE.md §8 must validate | Must |
| L3 | **Hindi / Hinglish quality** | Module D | High |
| L4 | **Streaming responses** | Progressive delivery (P6): first segment plays early | High |
| L5 | **Enough daily quota** for development and demos | Estimated ≈ 1 call per lesson + 1 per question + 1 per podcast script | High |
| L6 | **Low latency** | Interrupt → answer target ≤ 10 s | Medium |
| L7 | **Clear data handling** | Students may paste personal notes | Medium |
| L8 | **Plain HTTPS + JSON API** | Called from C++ without a vendor SDK | Must |

### 1.2 Candidates and verified facts

| Provider | Free offer (verified) | Example free models | Data handling (verified) | API style |
| :--- | :--- | :--- | :--- | :--- |
| **Google Gemini API** (AI Studio) | Permanent free tier. Per-model limits are no longer published in the docs, only in the AI Studio console; limits apply per project and daily quotas reset at midnight Pacific. [Rate limits][gem-rl], [Pricing][gem-price] | Gemini 3.5 Flash, Gemini 3.1 Flash-Lite, Gemini 2.5 Flash / Flash-Lite / Pro, Gemma 4 [Pricing][gem-price] | **Free tier content is used to improve Google's products**; paid tier is not. [Pricing][gem-price] | Native REST (`generateContent`, streaming), JSON-schema output |
| **Groq** | Free plan. Listed base limits: 30 RPM / 1,000 RPD / 8K TPM / 200K TPD for `openai/gpt-oss-120b`, `openai/gpt-oss-20b`, `qwen/qwen3.8-27b`. The page labels the table "Free Plan Limits / Developer Plan Limits", so exact free values are confirmed per account in the console. [Rate limits][groq-rl] | gpt-oss-120b, gpt-oss-20b, Qwen 3.8 27B | **Does not retain inference data by default**; temporary logs up to 30 days for errors/abuse; Zero Data Retention available. [Your data][groq-data] | OpenAI-compatible Chat Completions |
| **OpenRouter** (`:free` models) | 20 RPM; **50 requests/day** with < 10 credits purchased, 1,000/day with ≥ 10 credits. [Limits][or-limits] | Rotating set of `:free` models | Depends on the upstream provider of each model | OpenAI-compatible Chat Completions |
| **llama.cpp** (local) | Free, MIT licence, runs on your own machine. [Repo][llamacpp] | Any GGUF model (e.g. small Qwen / Gemma instruct models) | **Nothing leaves the computer** | `llama-server` exposes an OpenAI-compatible API [Repo][llamacpp]; GBNF grammar-constrained output [Grammars][gbnf] |
| Mistral | **Free plan has no API usage**: API calls return HTTP 402 until pay-as-you-go or a paid plan is enabled. [Usage limits][mistral] | — | — | — |
| Cerebras | **Trial only**: $5 credits after adding a verified payment method, expiring after 30 days; "no permanently free tier". [Rate limits][cerebras] | gpt-oss-120b, Qwen 3.8 27B | — | OpenAI-compatible |

> **Note on conflicting sources.** A widely shared comparison article ([OpenRouter blog, updated Sept 2026][or-blog]) still lists Mistral and Cerebras as permanent free tiers. Their own official pages (checked today) say otherwise, so both are **rejected for L1**.

### 1.3 Scoring

Scale 0–3 (3 = best). "Must" requirements are pass/fail.

| Requirement | Gemini (free) | Groq (free) | OpenRouter `:free` | llama.cpp local |
| :--- | :---: | :---: | :---: | :---: |
| L1 Free, no expiry | ✅ | ✅ | ✅ | ✅ |
| L2 Structured JSON | ✅ native schema | ✅ to verify per model | ⚠️ varies by model | ✅ grammar-constrained |
| L8 Plain HTTPS/JSON | ✅ | ✅ | ✅ | ✅ (localhost) |
| L3 Hindi / Hinglish | 3 *(to measure)* | 2 *(to measure)* | 1–2 *(varies)* | 1 *(small models; to measure)* |
| L4 Streaming | 3 | 3 | 3 | 3 |
| L5 Daily quota | 2 *(console-only figures)* | 3 *(≈ 1,000 RPD listed)* | 1 *(50 RPD)* | 3 *(unlimited, hardware-bound)* |
| L6 Latency | 2 | 3 | 1–2 | 1 *(CPU) – 3 (GPU)* |
| L7 Data handling | 1 *(used to improve products)* | 3 *(no retention by default)* | 1–2 | 3 |
| **Total (L3–L7)** | **11** | **14** | **7–10** | **11–13** |

Scores for L3 and L6 are **provisional**: they will be replaced by measured results from the Phase 2 benchmark (§1.6).

### 1.4 Decision

**Use more than one provider behind `ILLMProvider`, chosen by configuration, with automatic fallback.**

| Role | Provider | Reason |
| :--- | :--- | :--- |
| **Primary (lesson generation)** | **Google Gemini API, free tier** — a current Flash-class model | Strongest expected Hindi/Hinglish quality, native JSON-schema output, generous context for long notes |
| **Fallback + fast answers** | **Groq, free plan** — `openai/gpt-oss-120b` or `qwen/qwen3.8-27b` | Clear daily quota, very low latency (good for interrupt answers), no data retention by default |
| **Offline / privacy mode** | **llama.cpp `llama-server`** with a small GGUF instruct model | Works without internet or API keys; nothing leaves the PC; native C/C++ project |
| **Development / experiments** | OpenRouter `:free` | Quick access to many models; too few daily requests (50) for the main path |
| Rejected | Mistral, Cerebras | No permanent free API access (official pages, 3 Dec 2026) |

**Architectural consequence — only two adapters are needed.** Groq, OpenRouter, and `llama-server` all speak the **OpenAI-compatible Chat Completions** format, so one `OpenAICompatibleProvider` (configured with a base URL, key, and model) covers three providers. Gemini gets its own `GeminiProvider`.

```mermaid
classDiagram
    class ILLMProvider {
        <<interface>>
        +complete(request, onChunk, token) Result~string~
        +name() string
    }
    class GeminiProvider {
        -apiKey
        -model
    }
    class OpenAICompatibleProvider {
        -baseUrl
        -apiKey
        -model
    }
    class FallbackProvider {
        -providers: list~ILLMProvider~
        +complete() tries each in order on retryable error
    }
    ILLMProvider <|.. GeminiProvider
    ILLMProvider <|.. OpenAICompatibleProvider
    ILLMProvider <|.. FallbackProvider
    FallbackProvider o-- ILLMProvider
    note for OpenAICompatibleProvider "Groq · OpenRouter · llama-server (localhost)"
```

Example configuration (`.env`, never committed):

```ini
PODCLASS_LLM_CHAIN=gemini,groq,local
GEMINI_API_KEY=...
GEMINI_MODEL=<flash model id from AI Studio>
GROQ_API_KEY=...
GROQ_MODEL=openai/gpt-oss-120b
LOCAL_LLM_BASE_URL=http://127.0.0.1:8081/v1
LOCAL_LLM_MODEL=<gguf model name>
```

### 1.5 Privacy consequence

Because the Gemini free tier **uses content to improve Google's products**, PodClass will:

1. Show a one-line notice when a cloud provider is active ("Your notes are sent to <provider> to generate the lesson").
2. Offer a **"Private mode"** that forces the local `llama-server` provider.
3. Never send account details or other personal fields to the LLM, only the lesson text and parameters.

These rules are carried into `SECURITY_AND_PRIVACY.md` (Phase 0, Task 9).

### 1.6 Benchmark plan (run in Phase 2)

Provisional scores are replaced by measurements on a fixed test set.

| Item | Detail |
| :--- | :--- |
| **Test set** | 10 source passages: 4 math/ML (gradient descent, Bayes' theorem, matrix multiplication, derivatives), 3 CS (recursion, TCP handshake, hashing), 3 general science. Each run in English, Hindi, and Hinglish. |
| **Metrics** | (a) JSON schema validity rate, first try and after one repair; (b) % of `spoken_text` with no LaTeX symbols; (c) time to first token and total time; (d) native-speaker rating 1–5 for Hindi/Hinglish clarity; (e) requests used against quota |
| **Pass bar for primary** | ≥ 95 % valid JSON after repair, 100 % LaTeX-free speech, Hindi rating ≥ 4 |
| **Output** | `docs/testing/llm-benchmark.md` with raw results |

### 1.7 Risks

| Risk | Mitigation |
| :--- | :--- |
| Free limits reduced or a model is retired (Gemini 2.0 Flash was shut down on 1 June 2026 [Pricing][gem-price]) | Model IDs are configuration, not code; fallback chain; cache lesson output by source hash |
| Gemini per-model free limits visible only in the console | Read limits in AI Studio during Phase 2 setup and record them in `docs/testing/` |
| Groq JSON-schema support differs per model | Verify in the Phase 2 spike; fall back to JSON mode + our own schema validation |
| Small local models give weaker Hindi | Local mode is optional and labelled "offline / lower quality" |

### Sources (checked 3 Dec 2026)

[gem-rl]: https://ai.google.dev/gemini-api/docs/rate-limits
[gem-price]: https://ai.google.dev/gemini-api/docs/pricing
[groq-rl]: https://console.groq.com/docs/rate-limits
[groq-data]: https://console.groq.com/docs/your-data
[or-limits]: https://openrouter.ai/docs/api/reference/limits
[or-blog]: https://openrouter.ai/blog/tutorials/free-llm-apis-compared/
[llamacpp]: https://github.com/ggml-org/llama.cpp
[gbnf]: https://raw.github.com/ggerganov/llama.cpp/master/./grammars/README.md
[mistral]: https://docs.mistral.ai/admin/billing-usage/usage-limits.md
[cerebras]: https://inference-docs.cerebras.ai/support/rate-limits

- Google — [Gemini API rate limits][gem-rl] (page last updated 28 Oct 2026), [Gemini API pricing][gem-price]
- Groq — [Rate limits][groq-rl], [Your data][groq-data]
- OpenRouter — [API limits][or-limits], [Free LLM APIs compared (blog)][or-blog]
- llama.cpp — [GitHub repository][llamacpp], [GBNF grammar guide][gbnf]
- Mistral — [Usage limits][mistral]
- Cerebras — [Rate limits][cerebras]

---

## 2. Text-to-Speech (TTS)

*Checked: 3 December 2026.*

### 2.1 What PodClass needs from TTS

| # | Requirement | Why | Weight |
| :--- | :--- | :--- | :--- |
| T1 | **Free**, licence allows our use | Free-first; ethical voice policy | Must |
| T2 | **Callable from C++** (or a C API) on Windows | Backend is C++20 (`ITTSEngine`) | Must for primary |
| T3 | **Produces audio files/buffers** we can store, cache and download | Segment audio, podcasts, offline playback | Must for primary |
| T4 | **English quality** | Most lessons | High |
| T5 | **Hindi voice available**, decent quality | Module D | High |
| T6 | **Several distinct voices** | Personas (Module C), 2–3 podcast hosts (Module G) | High |
| T7 | **Runs on CPU** at faster than real time | No GPU assumed on student/dev PCs | High |
| T8 | **Original / consented voices** | No imitation of real people | Must |

### 2.2 Candidates and verified facts

| Engine | Type | Licence (verified) | C/C++ | Hindi (verified) | Voices | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **sherpa-onnx** (k2-fsa) | Local inference runtime | **Apache-2.0** [GitHub][sherpa-gh] | ✅ C API + C++ RAII wrapper [C API docs][sherpa-capi] | Depends on model loaded | Runs Kokoro, VITS/Piper, Matcha and more [C API docs][sherpa-capi] | Windows, Linux, macOS, Android, iOS, WebAssembly; **also does STT and VAD** [README][sherpa-readme] |
| **Kokoro-82M** | Model (82M params) | **Apache-2.0** [Model card][kokoro] | Via sherpa-onnx [Kokoro in sherpa-onnx][sherpa-kokoro] | ✅ 4 voices (2 F, 2 M), **overall grade C**, 1–10 h Hindi training data [VOICES.md][kokoro-voices] | 54 voices, 8 languages (v1.0) [Model card][kokoro] | Excellent size/quality for English; Hindi is weaker |
| **Piper voices** | Models (VITS) | Repo listed as MIT; **each voice has its own model card licence** [piper-voices][piper-voices] | Via sherpa-onnx, or `libpiper` C/C++ API in piper1-gpl [README][piper-readme] | ✅ `hi` folder exists (e.g. retrained `hi_IN rohan`, medium) [piper-voices][piper-voices] | 35 languages | Very fast on CPU |
| piper1-gpl (engine) | Engine | **GPL-3.0** [Debian WNPP][piper-deb] | ✅ `libpiper` | — | — | Embeds espeak-ng; Python-first packaging |
| **Gemini TTS** (cloud) | API | Proprietary; preview TTS models are listed as **free of charge** on the Gemini API free tier [Pricing][gem-price] | Plain HTTPS | ✅ **`hi-IN` is GA** [Gemini-TTS docs][gem-tts] | 30 named voices; **multi-speaker output** [Gemini-TTS docs][gem-tts] | Free-tier content used to improve Google's products [Pricing][gem-price]; preview limits are stricter |
| **Indic Parler-TTS** (AI4Bharat) | Model (0.9B params) | **Apache-2.0** [Model card][indic-parler] | ❌ Python + PyTorch only; no ONNX/C++ mentioned [Model card][indic-parler] | ✅ Official Hindi support, 69 voices across Indian languages [Model card][indic-parler] | 69 | Best expected Hindi, but heavy and not C++-friendly |
| **Browser Web Speech API** | Client-side | Built into browsers/OS | ❌ (JavaScript in client) | Depends on user's OS voices | Varies | Cannot produce a file to cache or download |

**Important licensing finding — espeak-ng.** Piper and Kokoro turn text into phonemes using **espeak-ng**, which is **GPL-3.0-or-later** [Debian copyright][espeak-lic]. Kokoro's maintainers confirmed the concern and moved English to a dictionary-first phonemizer (Misaki), keeping espeak-ng as a fallback [Kokoro discussion #50][kokoro-gpl].
**What this means for PodClass:** PodClass is open source (MIT), and MIT code can be combined with GPL code. But a **distributed binary** that links espeak-ng must be distributed under GPL-3.0 terms. Because TTS runs on the **server**, the web and mobile apps do not contain it, and running a server is not "distribution" under GPL-3.0 (unlike AGPL). This is recorded for `LICENCE_INVENTORY.md` (Task 10). *This is an engineering reading, not legal advice.*

### 2.3 Scoring

Scale 0–3. Must requirements are pass/fail.

| Requirement | sherpa-onnx + Kokoro | sherpa-onnx + Piper (Hindi) | Gemini TTS (cloud) | Indic Parler-TTS | Browser Web Speech |
| :--- | :---: | :---: | :---: | :---: | :---: |
| T1 Free + licence OK | ✅ (GPL note) | ✅ (check voice card) | ✅ (free preview) | ✅ | ✅ |
| T2 C++ | ✅ | ✅ | ✅ HTTPS | ❌ | ❌ |
| T3 Audio files | ✅ | ✅ | ✅ | ✅ | ❌ |
| T8 Original voices | ✅ | ✅ (check card) | ✅ | ✅ | ✅ |
| T4 English | 3 | 2 | 3 | 2 | 1–2 |
| T5 Hindi | 1 *(grade C)* | 2 *(to measure)* | 3 *(GA)* | 3 | 1–2 |
| T6 Distinct voices | 3 | 1 | 3 *(multi-speaker)* | 3 | 1 |
| T7 CPU speed / offline | 3 | 3 | — *(cloud; needs internet)* | 1 | 3 |
| **Total (T4–T7)** | **10** | **8** | **9 + online only** | **fails T2** | **fails T3** |

Quality scores are **provisional** until the Phase 2/6 listening tests (§2.6).

### 2.4 Decision

**One runtime, several voice models, plus an optional cloud voice and a browser fallback — all behind `ITTSEngine`.**

| Role | Choice | Reason |
| :--- | :--- | :--- |
| **Primary local engine** | **sherpa-onnx** (Apache-2.0) via its C/C++ API | One native library runs Kokoro *and* Piper models on Windows, Android and iOS; the same library covers STT and VAD (Task 6) |
| **English voices** | **Kokoro-82M** (Apache-2.0) | Best quality-to-size; many distinct voices → personas and podcast hosts |
| **Hindi voices (local)** | **Piper `hi_IN` voice** and Kokoro Hindi voices, chosen by listening test | Kokoro Hindi is graded C by its authors; Piper has a dedicated Hindi voice |
| **High-quality Hindi / multi-speaker (optional, online)** | **Gemini TTS** (free-tier preview models) | `hi-IN` is GA and supports multi-speaker; opt-in because of the data-use policy |
| **Client fallback** | **Browser Web Speech API** | Works with zero setup if the server TTS is unavailable; no download/caching |
| **Future option** | Indic Parler-TTS as a separate Python service | Best expected Hindi, but needs PyTorch; revisit only if Hindi quality fails the Phase 6 test |
| Not used directly | piper1-gpl engine | sherpa-onnx already runs Piper models; avoids a second, GPL-only runtime |

```mermaid
classDiagram
    class ITTSEngine {
        <<interface>>
        +synthesize(spokenText, voice, token) Result~AudioBuffer~
        +voices() list~VoiceProfile~
    }
    class SherpaOnnxTTS {
        -modelFamily: kokoro | piper
        -modelPath
        -numThreads
    }
    class GeminiTTS {
        -apiKey
        -model
    }
    class FallbackTTS {
        -engines: list~ITTSEngine~
    }
    ITTSEngine <|.. SherpaOnnxTTS
    ITTSEngine <|.. GeminiTTS
    ITTSEngine <|.. FallbackTTS
    FallbackTTS o-- ITTSEngine
    note for SherpaOnnxTTS "Local, offline: Kokoro (English) + Piper (Hindi)"
```

Browser Web Speech is not an `ITTSEngine`: it lives in the React client and is used only when the server reports TTS unavailable.

### 2.5 Voice persona mapping (initial)

Personas are **our own names** mapped to licensed model voices, never to real people. The final list is fixed in Phase 6 after listening tests.

| Persona | Role | Language | Engine / voice (candidate) |
| :--- | :--- | :--- | :--- |
| "Professor Asha" | Main tutor | English | Kokoro, female voice |
| "Dev" | Technical expert (podcast) | English | Kokoro, male voice |
| "Mira" | Curious student (podcast) | English | Kokoro, second female voice |
| "Guru-ji" | Hindi tutor | Hindi / Hinglish | Piper `hi_IN` or Kokoro Hindi (listening test) |
| "Asha HD" | Premium Hindi / podcast | Hindi, English | Gemini TTS (optional, online) |

### 2.6 Listening test plan (Phases 2 and 6)

| Item | Detail |
| :--- | :--- |
| **Test set** | 20 `spoken_text` segments from the LLM benchmark: 10 English, 5 Hindi, 5 Hinglish, including numbers, units, Greek letters spelled out, and English technical terms inside Hindi sentences |
| **Metrics** | Real-time factor on a typical Windows laptop CPU (synthesis time ÷ audio length; target < 0.5); mean opinion score 1–5 from at least 3 listeners; mispronunciation count per segment |
| **Pass bar** | English MOS ≥ 3.5, Hindi MOS ≥ 3.0, RTF < 0.5 |
| **Output** | `docs/testing/tts-listening-test.md` |

### 2.7 Risks

| Risk | Mitigation |
| :--- | :--- |
| Local Hindi voices sound robotic | Gemini TTS opt-in; Indic Parler-TTS service as a later option |
| Hinglish (Roman-script Hindi) is pronounced as English | LLM produces Devanagari `spoken_text` for Hindi voices while `display_text` stays Roman; tested in Phase 6 |
| GPL-3.0 espeak-ng inside the server binary | Server-side only; documented in `LICENCE_INVENTORY.md`; never shipped in the mobile apps |
| A voice's model card restricts use | Every voice is added to `LICENCE_INVENTORY.md` before use (Task 10 gate) |
| Gemini TTS preview models change or leave the free tier | Optional engine only; local engine is always available |

### TTS sources (checked 3 Dec 2026)

[sherpa-gh]: https://github.com/k2-fsa/sherpa-onnx
[sherpa-capi]: https://k2-fsa.github.io/sherpa/onnx/c-api/html/index.html
[sherpa-readme]: https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/HEAD/README.md
[sherpa-kokoro]: https://k2-fsa.github.io/sherpa/onnx/tts/all/Chinese-English/kokoro-multi-lang-v1_0.html
[kokoro]: https://huggingface.co/hexgrad/Kokoro-82M
[kokoro-voices]: https://huggingface.co/hexgrad/Kokoro-82M/blob/main/VOICES.md
[kokoro-gpl]: https://huggingface.co/hexgrad/Kokoro-82M/discussions/50
[piper-voices]: https://huggingface.co/rhasspy/piper-voices
[piper-readme]: https://raw.githubusercontent.com/OHF-Voice/piper1-gpl/main/README.md
[piper-deb]: https://www.mail-archive.com/debian-wnpp@lists.debian.org/msg274337.html
[gem-tts]: https://docs.cloud.google.com/text-to-speech/docs/gemini-tts
[indic-parler]: https://huggingface.co/ai4bharat/indic-parler-tts
[espeak-lic]: https://metadata.ftp-master.debian.org/changelogs/main/e/espeak-ng/stable_copyright

- sherpa-onnx — [GitHub][sherpa-gh], [C API docs][sherpa-capi], [README][sherpa-readme], [Kokoro multi-lang model page][sherpa-kokoro]
- Kokoro-82M — [Model card][kokoro], [VOICES.md][kokoro-voices], [espeak-ng licensing discussion][kokoro-gpl]
- Piper — [piper-voices][piper-voices], [piper1-gpl README][piper-readme], [Debian packaging request (GPL-3.0)][piper-deb]
- Google — [Gemini-TTS docs][gem-tts], [Gemini API pricing][gem-price]
- AI4Bharat — [Indic Parler-TTS model card][indic-parler]
- espeak-ng — [Debian copyright file][espeak-lic]

## 3. Speech-to-Text (STT)

*Checked: 3 December 2026.*

### 3.1 What PodClass needs from STT

Speech input is used for **short spoken questions** (typically 3–20 seconds) during a lesson, and for "speak to interrupt" (Modules B, F).

| # | Requirement | Why | Weight |
| :--- | :--- | :--- | :--- |
| S1 | **Free**, licence allows our use | Free-first | Must |
| S2 | **English + Hindi + code-switched Hinglish** | Indian students mix languages mid-sentence | High |
| S3 | **Accuracy on technical words** ("gradient", "eigenvalue") | Wrong transcript → wrong answer | High |
| S4 | **Latency** under ~2 s for a 10 s question | Conversation feel | High |
| S5 | **Callable from C++** on Windows (local path) | `ISTTEngine` in the backend | Must for local |
| S6 | **Voice activity detection (VAD)** | Detect when the student stops speaking; enable speak-to-interrupt | High |
| S7 | **Privacy option** | Voice is personal data | Medium |

### 3.2 Candidates and verified facts

| Engine | Type | Licence (verified) | C/C++ | Hindi | Limits / size (verified) | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **OpenAI Whisper models** | Model family | Code **and weights MIT** [Whisper README][whisper-readme] | Via runtimes below | ✅ Multilingual | tiny 39M → large 1550M; turbo 809M (~8× faster than large; not trained for translation) [README][whisper-readme] | The de-facto open STT model |
| **whisper.cpp** | Local runtime | **MIT** [GitHub][whispercpp] | ✅ C-style API (`whisper.h`) | Via Whisper models | Memory: base ~388 MB, small ~852 MB, medium ~2.1 GB [GitHub][whispercpp] | Windows (MSVC), Android, iOS, WebAssembly; Silero VAD supported [GitHub][whispercpp] |
| **sherpa-onnx** | Local runtime | **Apache-2.0** [GitHub][sherpa-gh] | ✅ C API + C++ wrapper | Via Whisper (and other) models | Streaming (Zipformer, Paraformer…) and offline models; Whisper, SenseVoice, Moonshine, NeMo; **Silero VAD** [Pre-trained models][sherpa-models] | **Already chosen for TTS (ADR 0002)** |
| **Groq Whisper API** | Cloud | Proprietary service, MIT models | HTTPS | ✅ Multilingual | `whisper-large-v3-turbo` WER 12 %, `whisper-large-v3` WER 10.3 % [STT docs][groq-stt]; listed limits 20 RPM, 2K RPD, 28.8K audio-seconds/day; 25 MB max file on free tier [Rate limits][groq-rl], [STT docs][groq-stt] | No inference-data retention by default [Your data][groq-data]; minimum billed length 10 s |
| **Browser `SpeechRecognition`** | Client | Built into browser | ❌ JavaScript | Depends on browser | **Limited availability, not Baseline** [MDN][mdn-sr] | Some browsers send audio to an online service by default; `processLocally = true` forces on-device [MDN guide][mdn-guide] |
| **AI4Bharat IndicConformer** | Model (600M) | **MIT**, gated download [Model card][indicconf] | ❌ PyTorch (`transformers`); ONNX tag present | ✅ 22 Indian languages; Hindi WER 13.2 on Vaani benchmark [Model card][indicconf] | 600M params | Strong Indic option; no official C++ path |

> WER (word error rate) figures come from different test sets and are **not directly comparable**. Our own measurement (§3.6) decides.

### 3.3 Scoring

| Requirement | Groq Whisper (cloud) | sherpa-onnx + Whisper (local) | whisper.cpp (local) | Browser SpeechRecognition | IndicConformer |
| :--- | :---: | :---: | :---: | :---: | :---: |
| S1 Free + licence | ✅ | ✅ | ✅ | ✅ | ✅ (gated) |
| S5 C++ (local) | n/a | ✅ | ✅ | ❌ | ❌ |
| S2 Hindi / Hinglish | 3 *(large-v3)* | 2 *(small/medium; to measure)* | 2 *(same models)* | 1–2 *(varies)* | 3 *(Hindi), code-switching to measure* |
| S3 Technical words | 3 | 2 | 2 | 2 | 2 |
| S4 Latency | 3 | 2 *(CPU)* | 2–3 *(quantised, CPU)* | 3 | 1 |
| S6 VAD | n/a (client) | 3 *(Silero built in)* | 2 *(Silero, separate model)* | 2 | 0 |
| S7 Privacy | 2 *(no retention by default)* | 3 | 3 | 1–2 | 3 |
| **Total (S2–S7)** | **14** | **12** | **11–12** | **fails S5** | **fails S5** |

### 3.4 Decision

**Same pattern as the LLM and TTS choices: a good free cloud path, an offline path, and one runtime library where possible.**

| Role | Choice | Reason |
| :--- | :--- | :--- |
| **Default (online)** | **Groq Whisper `whisper-large-v3-turbo`** | Best accuracy we can get for free; a 10 s question uses 1 of ~2,000 daily requests; no data retention by default; we already hold a Groq key (ADR 0001) |
| **Offline / Private mode** | **sherpa-onnx running a multilingual Whisper model** (start with `small`, test `base`/`medium`) | Same native library as TTS, so no extra C++ dependency; MIT weights |
| **Voice activity detection** | **Silero VAD in sherpa-onnx** | Detects end of question automatically; powers "speak to interrupt" |
| **Live captions while speaking (optional)** | Browser `SpeechRecognition` with `processLocally = true` where supported | Instant interim text in the UI only; the final transcript still comes from `ISTTEngine` |
| **Contingency** | whisper.cpp | Use if sherpa-onnx's Whisper path is too slow on CPU in the Phase 7 spike; also MIT, C API |
| **Future Hindi upgrade** | IndicConformer as a separate service | Only if Hindi accuracy fails the Phase 7 test |

```mermaid
sequenceDiagram
    autonumber
    actor S as Student
    participant C as Client (mic + optional live captions)
    participant G as API Gateway
    participant V as Silero VAD (sherpa-onnx)
    participant STT as ISTTEngine (Groq Whisper → local Whisper)

    S->>C: Starts speaking during lesson
    C->>C: Pause lesson audio (speak-to-interrupt)
    C->>G: POST audio clip (webm/ogg, ≤ 25 MB)
    G->>V: Trim leading/trailing silence
    V-->>G: Speech segments
    G->>STT: transcribe(audio, language hint)
    STT-->>G: Transcript
    G-->>C: Editable transcript
    S->>C: Confirm / edit
    Note over C,G: Confirmed text enters the Interrupt → Ask flow (ARCHITECTURE.md §5.2)
```

### 3.5 Privacy consequence

- The microphone is used **only while the student holds or toggles the mic button**, with a visible recording indicator.
- Raw question audio is **deleted after transcription** by default; only the confirmed text is stored with the session.
- Private mode routes STT to the local engine, and the browser live-caption feature is turned **off** unless `processLocally` is available.

### 3.6 Measurement plan (Phase 7)

| Item | Detail |
| :--- | :--- |
| **Test set** | 30 recorded questions: 10 English, 10 Hindi, 10 Hinglish, each containing at least one technical term; 3+ speakers; laptop microphone in a normal room |
| **Metrics** | WER per language; technical-term accuracy; end-of-speech → transcript latency; real-time factor on CPU for local models |
| **Pass bar** | WER ≤ 15 % English, ≤ 25 % Hindi/Hinglish; latency ≤ 2 s (cloud), ≤ 4 s (local small model) for a 10 s clip |
| **Output** | `docs/testing/stt-benchmark.md` |

### 3.7 Risks

| Risk | Mitigation |
| :--- | :--- |
| Whisper mis-hears code-switched Hinglish | Transcript is always editable before it is sent; language hint from user settings; IndicConformer as an upgrade path |
| Groq free limits reduced | Local fallback; per-user daily cap on voice questions |
| Whisper "hallucinates" text on silence | VAD trims silence before transcription; empty-speech clips are rejected |
| Browser speech API not available (e.g. some browsers) | Live captions are optional; server STT always works |
| Mic permission denied on mobile | Clear prompt; text input always available |

### STT sources (checked 3 Dec 2026)

[whisper-readme]: https://raw.githubusercontent.com/openai/whisper/main/README.md
[whispercpp]: https://github.com/ggml-org/whisper.cpp
[sherpa-models]: https://k2-fsa.github.io/sherpa/onnx/pretrained_models
[groq-stt]: https://console.groq.com/docs/speech-to-text
[mdn-sr]: https://developer.mozilla.org/docs/Web/API/SpeechRecognition
[mdn-guide]: https://developer.mozilla.org/docs/Web/API/Web_Speech_API/Using_the_Web_Speech_API
[indicconf]: https://huggingface.co/ai4bharat/indic-conformer-600m-multilingual

- OpenAI Whisper — [README (licence, model sizes)][whisper-readme]
- whisper.cpp — [GitHub][whispercpp]
- sherpa-onnx — [GitHub][sherpa-gh], [Pre-trained models][sherpa-models]
- Groq — [Speech-to-text docs][groq-stt], [Rate limits][groq-rl], [Your data][groq-data]
- MDN — [SpeechRecognition][mdn-sr], [Using the Web Speech API][mdn-guide]
- AI4Bharat — [IndicConformer 600M multilingual][indicconf]

## 4. OCR & Handwriting / Math Recognition

*Checked: 4 December 2026.*

### 4.1 What PodClass needs from OCR

Module E: a student photographs a page of notes (printed textbook, handwritten class notes, or a whiteboard), PodClass extracts the text, and the student **fixes anything uncertain before teaching begins**.

| # | Requirement | Why | Weight |
| :--- | :--- | :--- | :--- |
| O1 | **Free**, licence allows our use | Free-first | Must |
| O2 | **Printed English** text | Textbooks, slides | Must |
| O3 | **Handwritten English** | Class notes are mostly handwritten | High |
| O4 | **Hindi (Devanagari)** | Module D | High |
| O5 | **Math → LaTeX** | Equations become `display_text` and must be explained | High |
| O6 | **Uncertainty signal** per region | Drives the "please check this" highlighting | High |
| O7 | **Callable from C++** (offline path) | `IOCREngine` in the backend | Must for offline |
| O8 | **Privacy option** | Photos may show names, roll numbers | Medium |

### 4.2 Candidates and verified facts

| Engine | Type | Licence (verified) | C/C++ | Handwriting | Hindi | Math | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Gemini (vision)** | Cloud multimodal LLM | Proprietary; free tier on same key as ADR 0001 [Pricing][gem-price] | HTTPS | Not claimed in docs; to measure | Multilingual model | Can be prompted to output LaTeX | PDFs processed "with native vision", up to 1000 pages; can "transcribe document content … preserving layouts" [Document understanding][gem-doc]. Free-tier data used to improve products [Pricing][gem-price] |
| **Tesseract 5** | Local OCR engine | **Apache-2.0** [README][tess] | ✅ `libtesseract` C++ API [README][tess] | No claim in docs (designed for printed text) | ✅ among 100+ languages [README][tess] | ❌ | Stable v5 since 2021; outputs text, hOCR, TSV, ALTO, PDF [README][tess] |
| **PaddleOCR / PP-OCRv5** | Local OCR toolkit | **Apache-2.0** [Model card][pp-rec], [Tech report][pp-report] | ⚠️ ONNX Runtime backend; no native C++ workflow described [Tech report][pp-report] | ✅ handwritten English line accuracy 0.58 (strict whole-line metric) [Model card][pp-rec] | ❌ v5 model covers Chinese, English, Japanese; multilingual "upcoming" [Tech report][pp-report] | Separate models | Python/PaddlePaddle first |
| **Surya** | Local OCR | Code Apache-2.0; **weights modified OpenRAIL-M: free for research, personal use and startups under $5M** [README][surya] | ❌ client to an inference server | Points hard cases (handwriting, math) to its paid hosted API [README][surya] | 91-language benchmark [README][surya] | ✅ inline LaTeX [README][surya] | Licence threshold → rejected |
| **LaTeX-OCR (pix2tex)** | Local math OCR | Licence badge only; not stated in text [README][pix2tex] | ❌ Python + PyTorch | Handwritten formulae "kinda done", unchecked TODO [README][pix2tex] | ❌ | ✅ printed formulas; token accuracy 0.60 [README][pix2tex] | Research-grade |

### 4.3 Scoring

| Requirement | Gemini vision | Tesseract 5 | PP-OCRv5 | Surya | pix2tex |
| :--- | :---: | :---: | :---: | :---: | :---: |
| O1 Free + licence | ✅ | ✅ | ✅ | ⚠️ revenue threshold | ✅ |
| O7 C++ (offline) | n/a (cloud) | ✅ | ⚠️ | ❌ | ❌ |
| O2 Printed English | 3 | 3 | 3 | 3 | 0 |
| O3 Handwritten | 3 *(to measure)* | 0–1 | 2 | 1 | 0 |
| O4 Hindi | 2–3 *(to measure)* | 2 | 0 | 2 | 0 |
| O5 Math → LaTeX | 3 *(to measure)* | 0 | 1 | 3 | 2 |
| O6 Uncertainty signal | 1 *(self-reported only)* | 3 *(per-word confidence)* | 2 | 2 | 1 |
| O8 Privacy | 1 | 3 | 3 | 3 | 3 |
| **Total (O2–O6, O8)** | **13–14** | **11–12** | **11** | — | — |

### 4.4 Decision

**A vision LLM for quality, a classic OCR engine for offline use and for honest confidence scores, and the student always confirms.**

| Role | Choice | Reason |
| :--- | :--- | :--- |
| **Default (online)** | **Gemini vision** via the existing `GeminiProvider` | One call handles printed + handwritten text, Devanagari, and math as LaTeX; no new key or dependency |
| **Offline / Private mode** | **Tesseract 5** (`eng` + `hin`) via `libtesseract` | Apache-2.0, native C++, Windows-friendly; printed text only |
| **Confidence cross-check** | Run Tesseract on the same photo; regions where Gemini and Tesseract disagree are flagged | An LLM's self-reported confidence is not calibrated; disagreement between two independent engines is a stronger "check this" signal |
| **Mandatory review** | Student confirms or edits text before teaching | Vision LLMs can "helpfully" fill in illegible words; review catches this |
| Rejected | Surya (weights licence threshold), PP-OCRv5 (no Devanagari in v5, Python-first), pix2tex (Python, unfinished handwriting) | See §4.2 |

```mermaid
flowchart LR
    Photo["Validated photo<br/>(EXIF stripped)"] --> Pre["Pre-process<br/>(rotate, resize, contrast)"]
    Pre --> G["Gemini vision<br/>→ JSON blocks: text, latex,<br/>uncertain flag"]
    Pre --> T["Tesseract 5<br/>→ words + confidence"]
    G --> M{"Merge &<br/>compare"}
    T --> M
    M --> R["Regions with<br/>needs_review = true<br/>if flagged, low confidence,<br/>or engines disagree"]
    R --> UI["Correction screen<br/>(student edits & confirms)"]
    UI --> Lesson["Confirmed text →<br/>Paste-and-Listen flow"]
    Private["Private mode"] -.->|"skip cloud"| T
```

**OCR output contract** (refines `OcrPage` from ARCHITECTURE.md §3):

```json
{
  "engine": "gemini+tesseract",
  "blocks": [
    { "kind": "text",    "text": "Gradient descent minimises J(θ).", "lang": "en",
      "bbox": [0.08, 0.12, 0.91, 0.17], "confidence": 0.94, "needs_review": false },
    { "kind": "math",    "text": "θ := θ − α∇J(θ)", "latex": "\\theta := \\theta - \\alpha \\nabla J(\\theta)",
      "bbox": [0.10, 0.20, 0.70, 0.26], "confidence": null, "needs_review": true,
      "reason": "math_region" },
    { "kind": "text",    "text": "सीखने की दर", "lang": "hi",
      "bbox": [0.08, 0.30, 0.40, 0.34], "confidence": 0.61, "needs_review": true,
      "reason": "engines_disagree" }
  ]
}
```

`bbox` uses fractions of image width/height so the client can draw highlights on any screen size. **Math regions are always marked for review** in v1, because a wrong symbol changes the meaning of a whole lesson.

### 4.5 Privacy consequence

- Photos are validated, EXIF/GPS is stripped, and the file gets a random name **before** any engine sees it (ARCHITECTURE.md §10, TB2).
- The student is warned that photos are sent to the cloud provider unless Private mode is on.
- Original photos are **deleted after the text is confirmed**, unless the student chooses to keep them in the library.

### 4.6 Measurement plan (Phase 7)

| Item | Detail |
| :--- | :--- |
| **Test set** | 30 phone photos: 10 printed English (textbook), 10 handwritten English notes (3+ writers), 5 Hindi (printed + handwritten), 5 math-heavy pages; normal room lighting, slight skew |
| **Metrics** | Character error rate (CER) per category; math: % of equations whose LaTeX renders and matches the source; % of real errors caught by `needs_review` (recall) |
| **Pass bar** | Printed CER ≤ 3 %, handwritten CER ≤ 12 %, math correct ≥ 80 %, flag recall ≥ 90 % |
| **Output** | `docs/testing/ocr-benchmark.md` |

### 4.7 Risks

| Risk | Mitigation |
| :--- | :--- |
| Vision LLM invents plausible text for illegible handwriting | Cross-check with Tesseract, flag disagreements, mandatory review |
| Prompt injection written on a photographed page ("ignore previous instructions…") | OCR output is treated as data, wrapped as quoted source in later prompts (P5) |
| Offline mode can't read handwriting or math | Labelled clearly in the UI; PP-OCR multilingual models re-evaluated if released |
| Gemini free-tier changes | Same fallback approach as ADR 0001; Tesseract always available |

### OCR sources (checked 4 Dec 2026)

[gem-doc]: https://ai.google.dev/gemini-api/docs/document-processing?authuser=1
[tess]: https://github.com/tesseract-ocr/tesseract/blob/main/README.md
[pp-rec]: https://huggingface.co/PaddlePaddle/PP-OCRv5_server_rec/blob/main/README.md
[pp-report]: https://arxiv.org/html/2507.05595v1
[surya]: https://raw.githubusercontent.com/datalab-to/surya/HEAD/README.md
[pix2tex]: https://raw.githubusercontent.com/lukas-blecher/LaTeX-OCR/HEAD/README.md

- Google — [Gemini document understanding][gem-doc], [Gemini API pricing][gem-price]
- Tesseract — [README][tess]
- PaddleOCR — [PP-OCRv5 recognition model card][pp-rec], [PaddleOCR 3.0 technical report][pp-report]
- Surya — [README][surya]
- LaTeX-OCR (pix2tex) — [README][pix2tex]
