# PodClass Technology Comparison

Evidence-based selection of AI and speech providers. Each section ends in a **decision** that fills a row of [ARCHITECTURE.md §12](ARCHITECTURE.md#12-decisions-deferred-to-later-tasks).

**Rules used in this document**

- Official documentation beats blog posts. When a third-party source disagreed with an official page, the official page was used and the disagreement noted.
- Free-tier limits change often. Every figure carries the date it was checked; re-check before relying on it.
- "Verified" means read on an official page on the date shown. "To measure" means we will benchmark it ourselves in the phase named.

| Section | Status |
| :--- | :--- |
| [1. Large Language Models (LLM)](#1-large-language-models-llm) | ✅ Phase 0, Task 4 |
| [2. Text-to-Speech (TTS)](#2-text-to-speech-tts) | ⏳ Phase 0, Task 5 |
| [3. Speech-to-Text (STT)](#3-speech-to-text-stt) | ⏳ Phase 0, Task 6 |
| [4. OCR & Handwriting / Math](#4-ocr--handwriting--math-recognition) | ⏳ Phase 0, Task 7 |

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

*Phase 0, Task 5. Not started.*

## 3. Speech-to-Text (STT)

*Phase 0, Task 6. Not started.*

## 4. OCR & Handwriting / Math Recognition

*Phase 0, Task 7. Not started.*
