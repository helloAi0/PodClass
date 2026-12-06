# Phase 3, Task 1 — The HTTP Server Skeleton

Study notes in the 13-step teaching format.

---

## 1. The concept — "A front door with rules"

Until now PodClass was a command-line program. Phase 3 lets a browser or phone talk to it over **HTTP**. Before any lesson endpoint exists, we build the **front door**: the code every request passes through, whatever it asks for. It decides, in one place: Is this client sending too fast? Is the body too big? Is it JSON? Does the endpoint exist? Did the handler crash? And it makes every error look the same, so the web app needs one error parser, not twenty.

Two design rules carry the task:
1. **The logic does not know about sockets.** `api/` (router, gateway, rate limiter, handlers) never includes the HTTP library. So it is tested with plain function calls. Only `transport/http_server.cpp` touches cpp-httplib (ADR 0005).
2. **Safe by default.** The server listens on `127.0.0.1` only (this computer), limits body size, and rate-limits each client.

## 2. The architecture

```mermaid
flowchart LR
    C["curl / browser"] -- "HTTP" --> HS["HttpServer<br/>(only file with httplib)"]
    HS -- "ApiRequest<br/>+ random request_id" --> GW["ApiGateway"]
    GW --> RL{"RateLimiter<br/>per client IP"}
    RL -- "too fast" --> E429["429 + Retry-After"]
    RL --> SZ{"body size"}
    SZ -- "too big" --> E413["413"]
    SZ --> RT{"Router"}
    RT -- "no path" --> E404["404"]
    RT -- "wrong method" --> E405["405 + Allow"]
    RT --> CT{"media type"}
    CT -- "not JSON" --> E415["415"]
    CT --> H["Handler<br/>(health now; lessons next)"]
    H -- "throws" --> E500["500 (no details leaked)"]
    H --> R["ApiResponse<br/>+ X-Request-Id, nosniff, no-store"]
```

## 3. The workflow — one request

1. cpp-httplib accepts the connection (thread pool of 8) and refuses bodies over 1 MiB itself (413).
2. `HttpServer` converts the library's request into an `ApiRequest`: lower-cased headers, query parameters, the client IP, and a **server-generated** `request_id` (never copied from the client, so a client cannot forge log lines).
3. `ApiGateway::handle` runs the checks above and calls the handler.
4. The `ApiResponse` is written back. Every response carries `X-Request-Id`; JSON responses carry `Cache-Control: no-store` so a private lesson is never cached by a shared proxy.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| **cpp-httplib server** | Accepts HTTP, thread pool | Blocking I/O: simple and debuggable; each SSE stream will hold a worker (ADR 0005) |
| **Token bucket** | Rate limit | Allows a burst, then a steady rate; refill is computed from elapsed time, so no timer thread |
| **Injectable clock** (`std::function`) | Testable time | Tests move a fake clock forward instead of sleeping |
| **Error envelope** | One JSON error shape | `{"error":{"code","message","retryable","request_id"}}`: the client branches on `code` and `retryable`, never on message text |
| **HTTP status mapping** | `ErrorCode` → status | 400 invalid, 404, 409, 422 blocked, 429, 502 provider, 504 timeout, 500 |
| **RAII server object** | Start/stop | Destructor stops and joins the thread; no leaked listeners in tests |

## 5. Folder and files

```text
backend/src/api/api_types.{hpp,cpp}     # ApiRequest/Response, json_response, error_response, status mapping
backend/src/api/router.{hpp,cpp}        # "/lessons/{id}" patterns; 404 vs 405
backend/src/api/rate_limiter.{hpp,cpp}  # token bucket per key
backend/src/api/api_gateway.{hpp,cpp}   # the policy pipeline
backend/src/api/core_routes.{hpp,cpp}   # GET /api/v1/health
backend/src/transport/http_server.{hpp,cpp}
backend/src/main.cpp                    # podclass_server --host --port
backend/tests/unit/{router,rate_limiter,api_gateway}_test.cpp
backend/tests/integration/http_server_test.cpp   # real sockets
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) Order of the checks matters**

```cpp
if (!limiter.allow(ip).allowed)   -> 429      // cheapest check first: stop abusers before any work
else if (body.size() > max)       -> 413
else route lookup                 -> 404 / 405
else wrong media type             -> 415      // only after we know the endpoint exists
else handler(request)
```

Rate limiting comes first because it protects everything below it, including the router.

**b) 404 and 405 are different**

```cpp
result.kind = result.allowed.empty() ? Lookup::Kind::NotFound : Lookup::Kind::MethodNotAllowed;
```

If the path exists for another method we answer 405 with an `Allow:` header. A client bug ("I POSTed to a GET endpoint") is then obvious.

**c) A trailing slash is a different path.** Our first `split` dropped the empty segment after a final `/`, so `/lessons/a/` matched `/lessons/{id}`. The unit test caught it; `split` now returns `{"a", ""}`.

**d) Exceptions never leak**

```cpp
catch (const std::exception&) { response = error_response(500, "internal", "unexpected server error", ...); }
```

`what()` may contain file paths or provider text. The client gets a generic message and the `request_id`; the details go to the server log (Phase 3, later).

**e) A bug found by a test: two servers on one port.** `PortAlreadyInUseGivesAClearError` failed: cpp-httplib's default option `SO_REUSEPORT` (Linux) let a second server bind the same port, and its Windows default `SO_REUSEADDR` lets another program take a port. We override with `SO_REUSEADDR` on POSIX (quick restarts only) and `SO_EXCLUSIVEADDRUSE` on Windows (**compiled by CI, not run by me**).

**f) Loopback by default.** `--host 0.0.0.0` prints a warning: there is no login yet (ADR 0006), so exposing the server beyond your PC would be unsafe.

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev                                   # 169 tests
.\build\dev\podclass_server.exe --port 8080
```

In a second window:

```powershell
curl.exe -i http://127.0.0.1:8080/api/v1/health
curl.exe -i -X POST http://127.0.0.1:8080/api/v1/health     # 405 with Allow: GET
curl.exe -i http://127.0.0.1:8080/nothing                    # 404 with the error envelope
```

## 9. Expected output

```text
HTTP/1.1 200 OK
X-Request-Id: req_17d47dad
X-Content-Type-Options: nosniff
Cache-Control: no-store
Content-Type: application/json

{"build":"PodClass 0.1.0 (...)","service":"podclass","status":"ok","uptime_seconds":1}
```

**What was actually run (Linux sandbox):** 169/169 tests (151 unit + 18 integration) with ASan/UBSan and with ThreadSanitizer, both clean. A real `curl` session against the running binary showed 200, 404, 405 with `Allow`, **413 for a 2 MB body**, and, in a 40-request burst, 200 for the first 28 then **429**. Ctrl+C stopped it cleanly. **Windows run: not by me** (CI builds and tests it).

## 10. Common problems

| Message | Fix |
| :--- | :--- |
| `cannot listen on 127.0.0.1:8080 (is another program using that port?)` | Use `--port 8081`, or find the program: `netstat -ano \| findstr :8080` |
| Windows Firewall prompt | Allow on **Private** networks only, or decline: loopback needs no firewall rule |
| `429` while testing by hand | Burst is 30 then 5/s; wait a few seconds |
| `415` from curl | Add `-H "Content-Type: application/json"` when sending a body |
| Browser shows nothing for `/` | There is no page at `/`; the API lives under `/api/v1/` |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `Router.*` (3) | Parameters, near-miss paths, 404 vs 405 |
| `RateLimiter.*` (5) | Burst, refill, cap, per-client buckets, disable |
| `ApiGateway.*` (6) + `ApiError.*` | Envelope, 413, 415, 429 + `Retry-After`, exception → 500 with no leak, status mapping |
| `HttpServer.*` (9, real sockets) | Health, 404/405, body + query + request id, 415, 413 envelope, 429, 500 then still serving, double start, port in use |

## 12. How it connects to the next module

**Task 2** adds persistence: a **SQLite repository** (lessons, segments, status) with migrations, and a **content-hashed audio store** (the file name is the hash of its bytes, so identical audio is stored once and URLs can be cached forever). Handlers in Tasks 3–5 will call that repository, and the "server restart keeps saved lessons" criterion depends on it.

## 13. GitHub workflow

Commit: `feat(phase-3): HTTP server skeleton - router, gateway limits, error envelope, health`, pushed to `main`.

---

### Interview questions

1. *Why keep handlers free of the HTTP library?* → Testable without sockets, and the library can be replaced by editing one file.
2. *404 vs 405?* → 404: nothing at that path. 405: the path exists but not for that method; the `Allow` header says which methods work.
3. *How does a token bucket work?* → Each client has up to N tokens; a request costs one; tokens refill at a steady rate (computed on demand from elapsed time). Bursts are allowed, sustained abuse is not.
4. *Why a server-generated request ID?* → Clients can send anything, including text that forges log lines; our ID is random and trustworthy, and it ties a user's error to the server log.
5. *Why loopback by default?* → An unauthenticated API reachable from the network is an open door; exposing it must be a deliberate choice.
6. *What does `Cache-Control: no-store` prevent?* → A shared proxy or browser cache keeping a private lesson or error response.
