# Phase 0, Task 4 — Choosing the LLM Provider

Study notes in the 13-step teaching format.

---

## 1. The concept — "How do you choose an AI model provider?"

You don't pick by hype. You write down **requirements** (free, structured JSON, Hindi, streaming, quota, latency, privacy, plain HTTP), check each candidate against **official documentation**, score them, and design so you can **switch later**.

## 2. The architecture result

```text
ILLMProvider (interface)
├── GeminiProvider              → Google Gemini API (primary)
├── OpenAICompatibleProvider    → Groq | OpenRouter | llama-server (localhost)
└── FallbackProvider            → tries providers in order on retryable errors
```

Key insight: Groq, OpenRouter and llama.cpp's server all use the **OpenAI Chat Completions format**, so one adapter covers three providers.

## 3. The workflow

Explanation Engine → `FallbackProvider.complete()` → Gemini. If that fails with a retryable error (429 rate limit, 5xx, timeout), the fallback provider tries Groq. In Private mode the chain is just `local`.

## 4. What the research found (3 Dec 2026, official pages)

| Provider | Finding |
| :--- | :--- |
| Gemini | Permanent free tier; per-model limits now shown only in the AI Studio console; **free-tier content is used to improve Google's products**; Gemini 2.0 Flash shut down 1 June 2026 |
| Groq | Free plan, about 30 RPM / 1,000 requests per day on listed models; **no retention of inference data by default** |
| OpenRouter | `:free` models: 20 RPM, **50 requests/day** (1,000 after buying 10 credits) |
| llama.cpp | MIT, C/C++, runs locally, OpenAI-compatible server, grammar-constrained output |
| Mistral | Free plan has **no API access** (HTTP 402) → rejected |
| Cerebras | **30-day trial only** → rejected |

Lesson learned: a popular comparison blog still listed Mistral and Cerebras as free. **Always check the official page.**

## 5–6. Files created

```text
TECHNOLOGY_COMPARISON.md                 # §1 LLM: requirements, facts, scores, decision, benchmark plan
docs/adr/0001-llm-provider-strategy.md   # Architecture Decision Record
docs/learning/phase-0-task-4.md          # these notes
```

## 7. Important ideas explained

- **Must vs. weighted requirements.** "Free" and "structured JSON" are pass/fail. Hindi quality, quota and latency are scored.
- **Provisional scores.** Quality and latency are estimates until the Phase 2 benchmark (10 passages × 3 languages; JSON validity, LaTeX-free speech, latency, native-speaker rating).
- **Privacy consequence.** Because the free Gemini tier uses your data, we add a notice and a **Private mode** that uses the local model.
- **ADR (Architecture Decision Record).** A one-page record of context → decision → consequences. Interviewers like these because they show reasoning, not just results.

## 8–9. Running it

Nothing to run yet. In Phase 2 you will create a `.env` with `GEMINI_API_KEY` and `GROQ_API_KEY` and run the benchmark.

## 10. Common problems (to expect in Phase 2)

- **HTTP 429 Too Many Requests** → you hit the free-tier limit. The fallback chain plus backoff handles it.
- **Model not found** → model retired. Change the model ID in `.env`; no code change needed.
- **Invalid JSON from the model** → schema validation, then one repair prompt, then fall back.

## 11. Testing

Every figure in the comparison is linked to an official source with the check date. The class diagram renders with `mmdc`.

## 12. What comes next

**Phase 0, Task 5:** compare text-to-speech engines (quality, Hindi voices, C++ integration, licences).

## 13. Git workflow

Commit: `docs(phase-0): compare LLM providers and record provider strategy ADR`.

---

### Likely interview questions

- *Which LLM did you use and why?* — Gemini free tier as primary for multilingual quality and native JSON schema output, Groq as a fast fallback with no data retention, and llama.cpp for offline/private mode, all behind one interface.
- *What if the free API shuts down?* — Model and provider are configuration. The fallback chain switches automatically, and local mode needs no API at all.
- *How do you get reliable JSON from an LLM?* — Schema-constrained output where supported, strict validation in our code, one repair attempt, then fallback.
- *What about user privacy?* — Free tiers may use data for training, so we show a notice, offer Private mode with a local model, and never send personal account fields.
