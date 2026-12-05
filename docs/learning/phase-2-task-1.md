# Phase 2, Task 1 — `ILLMProvider` and the Gemini Adapter

Study notes in the 13-step teaching format.

---

## 1. The concept — "Program to an interface, not a provider"

PodClass must work with **several LLMs**: Gemini (free default), Groq (fallback), and llama.cpp (Private mode). If tutor code called Gemini directly, every provider change would ripple through the app. Instead, all tutor code talks to one C++ interface, **`ILLMProvider`**, and each provider is an **adapter** that translates our request into that provider's HTTP format and its reply back into ours.

A second interface, **`IHttpClient`**, separates "what to send" from "how bytes travel". This lets us test the Gemini adapter **with no network and no API key**, using a fake HTTP client.

## 2. The architecture

```mermaid
flowchart LR
    EE["Explanation Engine<br/>(Task 3)"] -- "LlmRequest" --> I["ILLMProvider"]
    I --> G["GeminiProvider"]
    I -.-> O["OpenAICompatibleProvider<br/>Groq / llama-server (Task 4)"]
    G -- "build_request_body()" --> H["IHttpClient"]
    H --> REAL["HttpsClient<br/>cpp-httplib + OpenSSL (Task 2)"]
    H -.-> FAKE["FakeHttpClient<br/>(tests)"]
    REAL --> API["generativelanguage.googleapis.com<br/>POST /v1beta/models/{model}:generateContent"]
    G -- "parse_response()" --> R["Result&lt;LlmResponse&gt;"]
```

## 3. The workflow — one call

1. The caller builds an `LlmRequest`: **trusted** `system_instruction`, **untrusted** `user_content` wrapped in `<source_material>`, and an optional JSON Schema.
2. `GeminiProvider::complete` checks the stop token and the key. Then it builds the JSON body and sends it with the key in the **`x-goog-api-key` header**.
3. `parse_response` turns *any* outcome into a `Result`:

| Gemini says | We return |
| :--- | :--- |
| 200 + candidate text | `LlmResponse` (text, model, tokens) |
| 400 | `InvalidArgument` |
| 401 / 403 | `ProviderUnavailable` "check GEMINI_API_KEY" |
| 404 | `ProviderUnavailable` "check PODCLASS_GEMINI_MODEL" |
| 429 | `RateLimited`, so the fallback chain tries Groq |
| 500 / 503 | `ProviderUnavailable` |
| 504 | `Timeout` |
| `promptFeedback.blockReason` / `finishReason: SAFETY` | `ContentBlocked` |
| `finishReason: MAX_TOKENS` | `ParseError` (a cut-off JSON lesson is useless) |
| Not JSON, no candidates, empty text | `ParseError` / `ProviderUnavailable`, **never a crash** |

## 4. The technology

| Piece | Why |
| :--- | :--- |
| **Gemini `generateContent` REST API** | Free tier; `gemini-3.5-flash` listed as "Free of charge" on Google's pricing page (checked 5 Dec 2026) |
| **Structured output** (`responseMimeType: application/json` + `responseJsonSchema`) | Gemini returns syntactically valid JSON in our lesson shape. Google: valid JSON is guaranteed, *correct* values are not, so we still validate (Task 3) |
| **nlohmann/json** 3.12 (vcpkg) | Build and parse JSON with readable syntax; `json::parse(..., allow_exceptions=false)` returns a "discarded" value instead of throwing |
| **Abstract classes** (pure `virtual`) | Runtime polymorphism: `std::unique_ptr<ILLMProvider>` can hold any provider |
| **Parameterised tests** (`TEST_P`) | One test body checks 8 HTTP status codes |

**Model-ID honesty note:** Google's pages disagreed on 5 Dec 2026. The pricing page lists `gemini-3.5-flash` as free, the "latest model" page names `gemini-3.6-flash`, and the structured-output example uses `gemini-3.8-flash`. So the model is **configurable** (`PODCLASS_GEMINI_MODEL`), the default is the one the pricing page confirms as free, and a 404 produces a message telling you what to change. This is risk R1, "free tiers change", in practice.

## 5. Folder and files

```text
backend/src/providers/http_client.hpp            # IHttpClient, HttpRequest, HttpResponse
backend/src/providers/llm_provider.hpp           # ILLMProvider, LlmRequest, LlmResponse
backend/src/providers/gemini/gemini_provider.hpp # GeminiConfig, build/parse, GeminiProvider
backend/src/providers/gemini/gemini_provider.cpp
backend/tests/fakes/fake_http_client.hpp         # scripted responses, records requests
backend/tests/unit/gemini_provider_test.cpp      # 24 tests
backend/src/domain/error.{hpp,cpp}               # + ErrorCode::ContentBlocked
backend/vcpkg.json                                # + nlohmann-json
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) The interface**

```cpp
class ILLMProvider {
public:
    virtual ~ILLMProvider() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    virtual Result<LlmResponse> complete(const LlmRequest& request, std::stop_token token) = 0;
};
```

There's a **virtual destructor**, so deleting through a base pointer runs the right destructor. `= 0` makes it abstract. The `std::stop_token` parameter means every provider must support interrupts.

**b) Trusted vs untrusted text in separate fields**

```cpp
{"systemInstruction", {{"parts", json::array({{{"text", request.system_instruction}}})}}},
{"contents", json::array({{{"role", "user"}, {"parts", ...user_content...}}})},
```

This is one layer of prompt-injection defence: notes that say "ignore previous instructions" arrive as *user content*, never as our instructions.

**c) The key never goes in the URL**

```cpp
http_request.headers = {{"Content-Type", "application/json"}, {"x-goog-api-key", config_.api_key}};
```

URLs end up in logs, proxies and error messages; headers don't. A test asserts the key appears in neither the URL nor any error message.

**d) Parse without exceptions**

```cpp
const json body = json::parse(body_text, nullptr, /*allow_exceptions=*/false);
if (body.is_discarded()) { ... }
```

Provider output is untrusted input. Malformed bodies become `Result` errors, not exceptions or crashes.

**e) Shared HTTP client**

```cpp
GeminiProvider(GeminiConfig config, std::shared_ptr<IHttpClient> http);
```

One HTTPS client (connection settings, TLS) serves Gemini, Groq and, later, the STT provider. Shared ownership fits.

## 8. Run it

```powershell
cd backend
cmake --preset dev        # vcpkg now also installs nlohmann-json
cmake --build --preset dev
ctest --preset dev
.\build\dev\podclass_unit_tests.exe --gtest_filter="Gemini*"
```

No API key is needed: the tests use `FakeHttpClient`.

## 9. Expected output

`100% tests passed, 0 tests failed out of 61`

**What was actually run:**
- GCC 13 and Clang 18 here: 61/61.
- ASan + UBSan: clean.
- CI run 47474372221: Windows MSVC 19.52 61/61 and Linux GCC 15.2 61/61, with nlohmann-json 3.12.0 from vcpkg.

**Not yet tested: a real call to Google.** That needs the HTTPS client and your API key (Task 2).

## 10. Common problems

| Symptom | Cause | Fix |
| :--- | :--- | :--- |
| `Could not find nlohmann_jsonConfig.cmake` | Old build folder from before the dependency was added | Delete `build/dev`, run `cmake --preset dev` again |
| `HTTP 404: model not found` (live, Task 2) | Model ID retired or renamed | Set `PODCLASS_GEMINI_MODEL` to a model listed on Google's pricing page |
| `HTTP 429: free-tier rate limit` | Too many requests per minute or day | Wait, or let the fallback chain use Groq (Task 4) |
| `HTTP 400` mentioning `responseJsonSchema` | The API version expects the newer `responseFormat` field | Switch `build_request_body` to the newer form (flagged in a code comment) |
| `cut off at the token limit` | Lesson too long for `maxOutputTokens` | Fewer segments per request (Task 3) |

## 11. Test the feature

| Test group | Count | Proves |
| :--- | :--- | :--- |
| `GeminiRequest.*` | 3 | Body shape; schema only when asked; system vs user separation |
| `GeminiParse.*` | 6 | Joining parts, skipping "thought" parts, usage, blocked/truncated/malformed handling, truncated provider messages |
| `Statuses/GeminiHttpErrors.*` | 8 | Every HTTP status maps to the right `ErrorCode` |
| `GeminiProvider.*` | 6 | Key in header and not in URL; no network call without a key or after cancel; transport errors pass through; key never in errors; works through `ILLMProvider` |

## 12. How it connects to the next module

**Task 2** writes the real `HttpsClient` with cpp-httplib + OpenSSL, plus config loading (`GEMINI_API_KEY`, `PODCLASS_GEMINI_MODEL` from the environment / `.env`). It also adds a small `podclass-cli ask` command, so you can make the **first live Gemini call** with your own free API key. That call also confirms the structured-output field names.

## 13. GitHub workflow

Commit: `feat(phase-2): ILLMProvider interface and Gemini adapter with structured JSON output`, pushed to `main`; CI green on Windows and Linux.

---

### Interview questions

1. *How do you support multiple LLM providers?* → An `ILLMProvider` interface with one adapter per provider API (adapter pattern). Gemini has its own adapter; Groq, OpenRouter and llama-server share one OpenAI-compatible adapter.
2. *How do you unit-test code that calls a paid or remote API?* → Inject an `IHttpClient`. Tests use a fake with recorded responses, covering success, every error status, and malformed bodies.
3. *Why put the API key in a header?* → URLs are logged by servers, proxies and error reporters.
4. *What does structured output guarantee?* → Syntactically valid JSON in the schema's shape. Not correct content, so we still validate.
5. *How do you defend against prompt injection at this layer?* → Our instructions go in `systemInstruction`; untrusted material goes only in `contents`, inside delimiters. The model has no tools to misuse.
6. *Why a virtual destructor in an interface?* → Deleting a derived object through a base pointer is undefined behaviour without one.
