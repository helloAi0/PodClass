# ADR 0001 — LLM Provider Strategy

- **Status:** Accepted
- **Date:** 2026-12-03
- **Phase:** 0, Task 4
- **Details:** [TECHNOLOGY_COMPARISON.md §1](../../TECHNOLOGY_COMPARISON.md#1-large-language-models-llm)

## Context

PodClass needs an LLM that is free (no expiring trial), returns schema-valid JSON, handles Hindi/Hinglish, streams, and can be called from C++ over plain HTTPS. Free tiers change often: on 3 Dec 2026, official pages showed Mistral's free plan had no API access and Cerebras offered only a 30-day trial.

## Decision

1. Put all LLM access behind `ILLMProvider` with a configurable **fallback chain**.
2. **Primary:** Google Gemini API free tier (Flash-class model).
3. **Fallback / fast answers:** Groq free plan (`openai/gpt-oss-120b` or `qwen/qwen3.8-27b`).
4. **Offline / private mode:** local `llama-server` from llama.cpp (MIT).
5. **Experiments only:** OpenRouter `:free` models.
6. Implement only **two adapters**: `GeminiProvider` and `OpenAICompatibleProvider` (which covers Groq, OpenRouter and llama-server).

## Consequences

- **Positive:** No single-vendor lock-in; an offline path exists; small adapter surface; model IDs are configuration, not code.
- **Negative:** Output quality can differ between providers, so our own JSON schema validation must be strict. The Gemini free tier uses content to improve Google's products, so PodClass needs a privacy notice and a Private mode.
- **Follow-up:** Phase 2 benchmark replaces provisional quality and latency scores with measurements.
