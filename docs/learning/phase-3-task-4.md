# Phase 3, Task 4 — Live Progress: Server-Sent Events and Cancel

## 1. The concept — "Don't ask again and again; let the server tell you"

Until now a client learned about progress by **polling** `GET /lessons/{id}` every second. That wastes requests and still feels laggy. **Server-Sent Events (SSE)** keep *one* HTTP response open; the server writes small text messages into it whenever something happens. The browser's built-in `EventSource` reads them, and **reconnects by itself**, telling the server the last event number it saw (`Last-Event-ID`) so nothing is missed or repeated.

Why SSE and not WebSocket? Our traffic is one-directional (server → client), SSE is plain HTTP (proxies, auth and CORS work as usual), and reconnection with resume is built in.

## 2. The architecture

```
 LessonService (worker) ──publish──► EventHub ◄──wait_after── SSE handler (one per open stream)
        │                              (memory)                      │
        └─► repository (SQLite)  ◄──── replay_events() ──────────────┘   (if the hub no longer knows the lesson)
```

- **`EventHub`** — per lesson, an ordered list of events with ids 1, 2, 3 …; readers block on a condition variable until something newer than their id exists, a timeout passes, or the server stops.
- **`lesson_events`** — the *one* place that builds event payloads. Live events and database replays use it, so they are byte-identical (a test proves it).
- **`api/sse`** — the wire format only (`id:`, `event:`, `data:`).
- **`StreamSink` / `ApiResponse::stream`** — a handler may return a function instead of a body; the transport runs it on the connection's thread. `api/` still never includes the HTTP library.
- **`ApiRequest::server_stop`** — a stop token the server triggers first on shutdown, so open streams end and `stop()` cannot hang.

## 3. The workflow

1. `POST /lessons` → `LessonService::start` opens the hub stream **before** queuing the job (no lost first event).
2. Worker: after the title → `lesson.title`; after each stored segment → `segment.ready` (with `audio_url`); at the end exactly one terminal event.
3. The terminal event is published only if `finish()` *won* (the repository allows one finish). A late cancel after completion cannot produce a second ending.
4. `GET /lessons/{id}/events`: send `retry: 3000`, then loop `wait_after(id, last, 15 s)`; events → write; timeout → `: keepalive` comment (keeps proxies from closing an idle connection and detects dead clients); terminal event, failed write, or server stop → return.
5. Unknown to the hub (old lesson, or after a restart) → rebuild the events from the database with the same ids.

## 4. The technology

| Piece | Choice | Why |
| :--- | :--- | :--- |
| Streaming | cpp-httplib `set_chunked_content_provider` | already our server; one provider call runs the whole stream |
| Waiting | `std::condition_variable_any::wait_for(lock, stop_token, …)` | wakes on event, timeout **or** stop (C++20) |
| Cap | atomic counter + RAII slot (max 8) | each stream holds a worker thread (16 workers) |
| Cancel | `POST …/cancel` → `LessonService::cancel` | existing stop-token path; 202, 404, 409 |

Headers: `Content-Type: text/event-stream`, `Cache-Control: no-cache`, `X-Accel-Buffering: no` (tells nginx not to buffer).

## 5. Folder and files

`src/services/event_hub.{hpp,cpp}`, `lesson_events.{hpp,cpp}`, `lesson_json.{hpp,cpp}` (moved out of `api/`), `src/api/sse.{hpp,cpp}`; changed: `api_types.hpp`, `lesson_routes.*`, `lesson_service.*`, `transport/http_server.*`, `main.cpp`. Tests: `event_hub_test`, `sse_test`, `lesson_events_test`, `lesson_sse_routes_test`, `integration/sse_server_test`.

## 6. Complete code

In the repository (the files above). Smallest useful excerpt, the wait loop of the handler:

```cpp
while (!stop.stop_requested()) {
    auto batch = hub->wait_after(id, last, options.keepalive, stop);
    if (!batch.known) { /* replay from the database, then return */ }
    if (!send(batch.events)) return;                       // client gone
    if (!batch.events.empty() && batch.events.back().terminal) return;
    if (batch.events.empty() && !sink.write(sse_keepalive())) return;
}
```

## 7. Important code explained

- **Ids are per lesson and sequential**, so `Last-Event-ID: 3` means "send 4 onwards". The replay uses the same numbering: title (if any) is 1, segments follow, then the terminal event.
- **`open()` before `submit()`** closes a race where the worker publishes before anyone registered the stream. If submit is refused, `forget()` removes it.
- **Bounded memory:** only the newest 64 *finished* streams stay in the hub; older ones come from SQLite.
- **`StreamSlot`** is held by the response's closure; when the connection ends the closure is destroyed and the slot is released (tested).
- **A stream is not a normal response**, so the 15-second keepalive matters: it is the only way to notice a vanished client while nothing else happens (a failed write ends the handler).

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev                                   # 245 tests

.\build\dev\podclass_server.exe --port 8080
curl.exe -i -X POST http://127.0.0.1:8080/api/v1/lessons -H "Content-Type: application/json" -d "@body.json"
curl.exe -N http://127.0.0.1:8080/api/v1/lessons/lsn_xxxxxxxxxxxxxxxx/events      # -N = no buffering
curl.exe -N -H "Last-Event-ID: 3" http://127.0.0.1:8080/api/v1/lessons/lsn_xxxxxxxxxxxxxxxx/events
curl.exe -X POST http://127.0.0.1:8080/api/v1/lessons/lsn_xxxxxxxxxxxxxxxx/cancel
```

## 9. Expected output

```text
retry: 3000

id: 1
event: lesson.title
data: {"title":"Ohm's law"}

id: 2
event: segment.ready
data: {"audio_url":"/api/v1/audio/<hash>.wav","display_text":"Ohm's law", ...}
...
id: 5
event: lesson.completed
data: {"segment_count":3,"status":"completed","title":"Ohm's law"}
```

**What was actually run (Linux sandbox):** 245/245 tests (224 unit + 21 integration) on a plain-ASan/UBSan build and on ThreadSanitizer (3 runs, no reports). A **real run**: `podclass_server` + fake OpenAI-style LLM + real Kokoro voice; `curl -N` showed the 5 events above with real audio hashes; `Last-Event-ID: 3` returned only events 4 and 5; cancel after completion → `409`; Ctrl+C with a stream open made the `curl` end by itself (rc 0). **Not run:** a browser `EventSource`, a real Gemini/Groq call, Windows locally (CI).

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| `curl` shows nothing until the end | Use `curl -N` (no buffering); behind nginx keep `X-Accel-Buffering: no` |
| `429` on `/events` | 8 streams already open; close old tabs / `EventSource`s |
| Stream ends at once with only the final events | The lesson was already finished: you got the database replay |
| Browser reconnects forever | Server returned a non-200; open the URL in `curl -i` |
| Server hangs on Ctrl+C | Would be a streaming handler ignoring `server_stop`; covered by `StoppingTheServerEndsAnOpenStream...` |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `EventHub.*` (8) | order, wake-up, timeout, stop token, unknown stream, eviction, terminal closes |
| `Sse.*` (4) | wire format, multi-line data, framing safety |
| `LessonEvents.*` (4) | live events, **replay identical to live**, failed lesson, generating replay |
| `SseRoutes.*` (9) | DB replay, `Last-Event-ID`, live + keepalive, disconnect, server stop, 404, 429 + slot release, cancel 202/409/404 |
| `SseServer.*` (2) | real sockets: whole lesson over one connection; server stop ends an open stream |

## 12. How it connects to the next module

**Task 5:** the events carry `audio_url` links such as `/api/v1/audio/<hash>.wav`; nothing serves them yet. We add `GET /api/v1/audio/{hash}.wav` with `Range` requests (206) so a browser can seek and stream.

## 13. GitHub workflow

Commit: `feat(phase-3): SSE event stream and cancel endpoint`, pushed to `main`; check the CI run (Windows MSVC + Linux GCC).

---

### Interview questions

1. *SSE vs WebSocket?* → One-way push over plain HTTP, automatic reconnect with `Last-Event-ID`; WebSocket is for two-way traffic.
2. *How do you avoid losing events on reconnect?* → Per-lesson sequential ids; resume from the id; replay from the database when memory has forgotten the stream.
3. *Why a keepalive?* → Proxies close idle connections and a failed write is the only way to detect a vanished client.
4. *What stops a thread-per-stream design from exhausting the server?* → A cap of 8 streams on 16 workers, and stop tokens on shutdown.
