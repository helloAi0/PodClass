# Phase 2, Task 4 — OpenAI-Compatible Adapter and the Fallback Chain

Study notes in the 13-step teaching format.

## 1. The concept
Free AI tiers run out (HTTP 429) or go down. A tutor that dies at that moment is a bad tutor. The answer is **redundancy behind one interface**: `FallbackLlmProvider` *is an* `ILLMProvider` that holds a list of providers and tries them in order. The Explanation Engine neither knows nor cares.

## 2. The architecture
```mermaid
flowchart LR
    EE["ExplanationEngine"] --> FB["FallbackLlmProvider<br/>(is an ILLMProvider)"]
    FB -->|1| G["GeminiProvider"]
    FB -->|2| Q["OpenAiCompatProvider<br/>Groq"]
    FB -->|3| L["OpenAiCompatProvider<br/>local llama-server"]
    G & Q & L --> H["IHttpClient"]
```
The same OpenAI-compatible class serves Groq, OpenRouter and llama-server: only `base_url`, key and model differ.

## 3. The workflow
For each provider in order: call it. **Success** returns. **RateLimited / ProviderUnavailable / Timeout** moves to the next. **Anything else** stops at once.

| Error | Next provider? | Why |
| :--- | :--- | :--- |
| RateLimited, ProviderUnavailable, Timeout | Yes | Another provider may work |
| Cancelled | No | The student interrupted |
| InvalidArgument | No | Our request is wrong; every provider would reject it |
| ContentBlocked, ParseError | No | Returned to the engine, which repairs or reports |

If all fail, one error lists every provider's reason (`gemini: ...; groq: ...`).

## 4. The technology
| Piece | Note |
| :--- | :--- |
| Groq chat completions | `POST https://api.groq.com/openai/v1/chat/completions`, `Authorization: Bearer` |
| Strict structured output | `response_format: {type: json_schema, json_schema: {name, strict: true, schema}}`. Groq (docs, 2026-12-06): supported on `openai/gpt-oss-20b`, `openai/gpt-oss-120b`, `qwen/qwen3.8-27b`, `meta-models/muse-spark-open`; **all properties must be `required` and all objects `additionalProperties: false`**; no streaming with it |
| Groq limits (rate-limits page, Developer plan table) | gpt-oss-120b: 30 RPM, 1K RPD, 8K TPM, 200K TPD. Free-plan numbers are only in your Groq console; 429 carries `retry-after` |
| Decorator/composite pattern | A fallback that implements the same interface it wraps |

**Gate G4 status:** Groq's strict JSON-schema support is confirmed from docs for `gpt-oss-120b`. Community threads report it being ignored on some models, so our validator + repair remain the safety net. Real behaviour is confirmed only by a live call.

## 5. Files
```text
backend/src/providers/openai_compat/openai_compat_provider.{hpp,cpp}
backend/src/providers/fallback_llm_provider.{hpp,cpp}
backend/src/config/settings.*      # GROQ_API_KEY, PODCLASS_GROQ_MODEL, PODCLASS_LOCAL_LLM_URL/MODEL
backend/src/cli/main.cpp           # builds the chain from settings
backend/tests/unit/{openai_compat_provider,fallback_llm_provider}_test.cpp
```

## 6–7. Important code
**`make_strict_schema`** rewrites our lesson schema for strict mode: every object gets `additionalProperties:false` and `required` = all its properties; length/count keywords are removed (our validator still enforces them). One schema file, adapted per provider.

**The key never appears in the URL or errors** (tests check). A local llama-server sets `require_api_key=false` and sends no `Authorization` header.

**`last_used()`** is mutex-protected, because one chain may serve several jobs at once.

## 8. Run it
Add `GROQ_API_KEY` (free: https://console.groq.com/keys) to `backend\.env`, then:
```powershell
.\build\dev\podclass-cli.exe config          # shows which providers are set
.\build\dev\podclass-cli.exe lesson samples\newtons-second-law.txt
```
To watch fallback happen, set a wrong `PODCLASS_GEMINI_MODEL`: Gemini returns 404 (`ProviderUnavailable`) and Groq answers. (A bad *Gemini key* returns 400 and is deliberately **not** retried elsewhere.)

## 9. Expected / actual
129 tests (121 unit + 8 integration) pass on GCC and Clang; ASan/UBSan/TSan clean. Live Groq call: **not run** (no key, sandbox can't reach it).

## 10. Common problems
| Symptom | Fix |
| :--- | :--- |
| `groq HTTP 400 ... schema` | The model doesn't support strict mode; use a model from the list above |
| `all providers failed: gemini: ...; groq: ...` | Read both reasons; usually both quotas used up for today |
| Local server: `Connection refused` | Start `llama-server` first; URL must be `http://127.0.0.1:PORT/v1` |

## 11. Tests
Strict-schema rewrite; request body; every status mapping; finish reasons; Bearer header; no key leaks; local needs no key; fallback on 429/5xx/timeout; stops on the other errors; combined error lists all; empty chain; cancel.

## 12. Next
**Task 5:** `ITTSEngine` and the sherpa-onnx spike, so each segment's `spoken_text` becomes a WAV file (Gates G2/G3: model licences and the MSVC build).

## 13. Git
`feat(phase-2): OpenAI-compatible adapter, fallback chain, Groq/local settings`.

### Interview questions
1. *How do you handle a free API running out?* — A fallback chain behind the same interface; fall through only on errors another provider can fix.
2. *Why not retry on InvalidArgument?* — It's our bug; retrying elsewhere hides it and wastes quota.
3. *One adapter for three providers?* — They share the OpenAI wire format; differences are configuration.
