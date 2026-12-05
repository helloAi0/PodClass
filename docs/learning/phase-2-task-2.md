# Phase 2, Task 2 — HTTPS Client, Settings and `podclass-cli`

Study notes in the 13-step teaching format.

---

## 1. The concept

Task 1 decided *what* to send to Gemini. This task makes it actually travel: **HTTPS** (HTTP inside TLS encryption) to Google, with the **API key loaded from the environment** and never from source code. It also adds a small developer command, `podclass-cli`, so you can talk to the model from a terminal.

Three ideas carry the task:

1. **Isolation.** Only `transport/https_client.cpp` includes the HTTP library (ADR 0005). Swapping cpp-httplib for Drogon later touches one file.
2. **Secrets as configuration.** Keys come from environment variables or a git-ignored `.env` file. They are never logged, and never put in URLs.
3. **Cancellation all the way down.** Ctrl+C in the CLI (later: Interrupt in the app) stops the token, and the token **closes the socket**.

## 2. The architecture

```mermaid
flowchart LR
    ENV[".env file<br/>(git-ignored)"] --> L["config::layered()"]
    PENV["process environment<br/>(wins over .env)"] --> L
    L --> S["Settings<br/>key · model · proxy · CA file"]
    S --> CLI["podclass-cli ask"]
    CLI --> JOB["CancellableJob"]
    JOB --> G["GeminiProvider"]
    G --> HC["HttpsClient<br/>(only file including httplib.h)"]
    HC -- "TLS (OpenSSL, OS cert store)<br/>optional HTTP proxy CONNECT" --> GOOGLE["generativelanguage.googleapis.com"]
    SIG["Ctrl+C → sig_atomic_t flag"] --> CLI
    CLI -- "request_stop()" --> JOB
    JOB -. "stop_callback → client.stop()" .-> HC
```

## 3. The workflow — `podclass-cli ask "..."`

1. Read `.env` (BOM-tolerant), then layer the real environment over it.
2. No `GEMINI_API_KEY`? Print how to get one and exit **2**.
3. Build `HttpsClient` (proxy and CA from settings) and `GeminiProvider`.
4. Run `complete()` inside a `CancellableJob`. The main thread polls every 50 ms for Ctrl+C.
5. Print the answer (or the pretty JSON with `--json`). Model, tokens, finish reason and time go to stderr.
6. Exit codes: `0` ok · `1` usage · `2` configuration · `3` provider error · `4` cancelled.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| **cpp-httplib 0.69** (header-only) | HTTP/HTTPS client, and a server for our tests | One header, blocking API; `CPPHTTPLIB_OPENSSL_SUPPORT` turns on HTTPS |
| **OpenSSL 3.5** (via vcpkg) | TLS | Certificate verification is **always on**; on Windows cpp-httplib loads the system certificate store |
| **`std::stop_callback`** | Runs code when a token is stopped | Here it calls `client.stop()`, which shuts down the socket mid-read |
| **`.env` files** | Local configuration | Twelve-factor style: config in the environment; `.env.example` documents the keys |
| **`_dupenv_s`** | Read env vars on MSVC | `getenv` triggers warning C4996 (an error under `/WX`) |
| **`sig_atomic_t`** | Signal-handler flag | The only thing a signal handler may safely write |
| **Integration tests** | Real client vs a local server | Tests actual sockets, timeouts and cancellation; still no internet needed |

## 5. Folder and files

```text
backend/src/transport/url.{hpp,cpp}            # parse_url, parse_proxy
backend/src/transport/https_client.{hpp,cpp}   # HttpsClient : IHttpClient
backend/src/config/settings.{hpp,cpp}          # .env parser, env lookup, Settings
backend/src/cli/main.cpp                       # podclass-cli
backend/.env.example                           # documented settings, no values
backend/tests/unit/url_test.cpp                # 6 tests
backend/tests/unit/settings_test.cpp           # 7 tests
backend/tests/integration/https_client_test.cpp  # 7 tests (local server)
backend/vcpkg.json                             # + cpp-httplib[openssl], no default features
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) The socket closes when the student interrupts**

```cpp
const std::stop_callback on_stop(token, [&client] { client.stop(); });
result = client.Post(url->path, headers, request.body, content_type);   // blocks
```

`stop_callback` is RAII: registered when constructed, deregistered when it goes out of scope. If the token is stopped *while `Post` is blocked*, the callback runs on the stopping thread and closes the socket, so `Post` returns at once. Test: `StopTokenAbortsAnInFlightRequestQuickly` (the server would reply after 3 s; we're done in < 1.5 s).

**b) No plain HTTP to the internet**

```cpp
if (out.scheme == "http" && !local) return Error{InvalidArgument, "plain http:// is only allowed for localhost"};
```

A key sent over plain HTTP can be read by anyone on the network. Only `localhost` is exempt, for llama-server in Private mode. URLs with `user:pass@` are rejected too.

**c) Environment beats file**

```cpp
auto env = layered(process_environment(), std::move(dotenv));
```

Your `.env` is for your laptop. CI or a hosting platform sets real environment variables, which override it without editing files.

**d) Errors without secrets.** `.env` parse errors give the **line number only**, never the line's text, because it may be a key. `Settings::describe()` prints `GEMINI_API_KEY=(set)`.

**e) A real bug found by tests.** cpp-httplib reports an expired read timeout as `Error::Read`, the same code as a dropped connection. The integration test `ReadTimeoutIsTimeout` failed. Fix: if the call lasted at least the timeout, report `Timeout`. Why it matters: `Timeout` and `ProviderUnavailable` lead to different retry decisions in the fallback chain (Task 4).

**f) A Windows-only build failure found by CI.** MSVC flagged `warning C4702: unreachable code` *inside* `httplib.h` (code after a `throw`). `/WX` turned it into an error. Fix: `/wd4702` on only the two files that include `httplib.h`. Our own code keeps every warning.

## 8. Run it — your first live call

```powershell
copy backend\.env.example backend\.env    # then set GEMINI_API_KEY=... (free key: https://aistudio.google.com/apikey)
cd backend
cmake --build --preset dev
.\build\dev\podclass-cli.exe config
.\build\dev\podclass-cli.exe ask "Explain Newton's second law in two sentences."
.\build\dev\podclass-cli.exe ask --json "Explain gradient descent."
```

## 9. Expected output

```text
PodClass 0.1.0 (MSVC 19.52.xxxxx, C++20)
GEMINI_API_KEY=(set), model=gemini-3.5-flash, proxy=(none), extra CA file=(none)
```

```text
Asking gemini-3.5-flash (Ctrl+C to cancel)...
Newton's second law says ... F = ma ...

[model gemini-3.5-flash | 61 in / 48 out tokens | finish STOP | 1350 ms]
```

The answer text, token counts and time will differ. With `--json` you get `{"answer": "...", "key_points": [...]}`.

**What was actually run:**
- 81/81 tests (74 unit + 7 integration) on GCC 13 and Clang 18 here. ThreadSanitizer and ASan/UBSan were clean.
- CI run 47476032466: 81/81 on Windows MSVC 19.52 and Linux GCC 15.2.
- A real TLS call through this sandbox's proxy to an allowed host gave HTTP 200, with certificate verification on.
- `podclass-cli config` and the missing-key path behave as described.

**Not run: a live Gemini call.** This sandbox's network policy doesn't allow Google's API host ("Proxy connection failed"), and I don't have your key. **Your first run is the real test.** It also confirms the structured-output field names (ADR 0001 update).

## 10. Common problems

| Message | Meaning / fix |
| :--- | :--- |
| `GEMINI_API_KEY is not set` (exit 2) | Create `backend\.env` from `.env.example`, or `$env:GEMINI_API_KEY="..."` |
| `HTTP 400 ... API key not valid` | Typo or deleted key; create a new one in AI Studio |
| `HTTP 404: model not found` | Set `PODCLASS_GEMINI_MODEL` to a model listed as free on the pricing page |
| `HTTP 429: free-tier rate limit` | Wait a minute (per-minute limit) or until tomorrow (daily limit) |
| `HTTP 400` mentioning `responseJsonSchema` (only with `--json`) | API expects the newer `responseFormat` field; tell me and I'll switch it |
| `TLS certificate check failed` | Wrong system clock, or antivirus/college network inspecting HTTPS. Set `PODCLASS_CA_CERT_FILE` to the organisation's root CA |
| `Proxy connection failed` | Wrong `HTTPS_PROXY`, or the proxy blocks Google |
| Hindi answer shows `???` | Use Windows Terminal; the CLI already switches the console to UTF-8 |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `ParseUrl.PlainHttpOnlyForLocalhost`, `RejectsBadInput` | No unencrypted keys; no credentials in URLs |
| `ParseDotenv.ErrorsNameTheLineButNeverTheValue` | Secrets don't leak via error messages |
| `LoadSettings.RealEnvironmentOverridesDotenv` | Precedence rule |
| `HttpsClient.PostsBodyAndHeaders` | Real sockets, headers and body |
| `HttpsClient.ReturnsErrorStatusesAsResponsesNotErrors` | 4xx/5xx go to the provider's mapping |
| `HttpsClient.ReadTimeoutIsTimeout` | The bug above stays fixed |
| `HttpsClient.StopTokenAbortsAnInFlightRequestQuickly` | Interrupts close in-flight calls |
| `GeminiEndToEnd.ProviderAndHttpsClientWorkTogether` | The full stack against a fake Gemini server |

## 12. How it connects to the next module

**Task 3, the Explanation Engine:** a lesson JSON Schema (segments with `kind`, `display_text`, `spoken_text`), the teaching prompt with `<source_material>` delimiters, validation with `json-schema-validator`, one repair attempt, and checks that `spoken_text` has no LaTeX. `podclass-cli lesson notes.txt` will print a validated lesson.

## 13. GitHub workflow

Commits: `feat(phase-2): HTTPS client, settings from environment/.env, podclass-cli ask`, `fix(build): silence MSVC C4702 ...`, and `ci: cache vcpkg binaries` (OpenSSL took 6.5 min per Windows run without it).

---

### Interview questions

1. *How do you keep API keys safe?* → Env vars or a git-ignored `.env`; key in a header, never in a URL; never logged; errors don't echo secrets; HTTPS only, with verification always on.
2. *How do you cancel a blocking HTTP call?* → `std::stop_callback` on the request's `stop_token` closes the socket from another thread, so the blocking read returns.
3. *Unit vs integration tests here?* → Unit tests use a fake `IHttpClient` (pure logic). Integration tests run the real client against a local server (sockets, timeouts, cancellation).
4. *Why does CI matter for a Windows project?* → MSVC flagged a warning in a third-party header that GCC and Clang didn't; it would have broken your build.
5. *What is a CONNECT proxy?* → The client asks the proxy to open a TCP tunnel to `host:443`, then TLS runs end to end through it. The proxy can't read the traffic.
