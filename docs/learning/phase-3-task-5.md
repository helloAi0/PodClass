# Phase 3, Task 5 — Serving Audio: `GET /api/v1/audio/{hash}.wav` with `Range`

## 1. The concept — "Send only the bytes the player asks for"

A lesson event gives the browser `audio_url`. An `<audio>` element does not download a file once; it asks for **parts** (`Range: bytes=44-143`) so it can start playing early and let the listener **seek**. The server answers `206 Partial Content` with `Content-Range: bytes 44-143/150258`. Because the URL contains the SHA-256 of the file, the bytes behind it never change, so the response can be cached **forever** and the hash doubles as the `ETag`.

## 2. The architecture

```
<audio src="/api/v1/audio/<hash>.wav"> ──► ApiGateway ──► audio_routes ──► AudioStore.path_for(hash)
                                                              │                (64-hex check, no "../")
                                                              └─ parse_range() ─► read ONLY those bytes
```

`api/http_range` is a pure parser (no I/O), so every odd header is unit-tested.

## 3. The workflow

1. Name must be `<hash>.wav`; `AudioStore::path_for` validates 64 lowercase hex digits → otherwise **404** (never 400: do not reveal what is valid).
2. `If-None-Match` equals the ETag → **304**, no body.
3. `Range` parsed: none/unusable → **200** whole file; valid → **206**; start past the end → **416** with `Content-Range: bytes */size`.
4. Open the file, `seekg`, read exactly the requested length.

## 4. The technology

Standard `<filesystem>`/`<fstream>`, `std::from_chars` for strict digit parsing. Headers: `Accept-Ranges: bytes`, `ETag`, `Cache-Control: public, max-age=31536000, immutable`. Only **one** range is supported; `bytes=0-5,10-20` is ignored (answered in full), which the HTTP specification allows.

## 5. Folder and files

`src/api/http_range.{hpp,cpp}`, `src/api/audio_routes.{hpp,cpp}`; changed `transport/http_server.cpp`, `main.cpp`. Tests: `http_range_test`, `audio_routes_test`, and one in `integration/http_server_test.cpp`.

## 6. Complete code

In the repository. The range rules in short:

| Header | Result |
| :--- | :--- |
| `bytes=0-99` | first 100 bytes |
| `bytes=900-` | from 900 to the end |
| `bytes=-100` | the last 100 bytes |
| `bytes=500-99999` | end clamped to the file |
| `bytes=5000-` on a 1000-byte file | 416 |
| `bytes=abc-`, `bytes=5-2`, `items=0-5`, two ranges | ignored → 200 whole |

## 7. Important code explained

- **Reading only the range** keeps memory small and makes seeking cheap. A safety cap (256 MB) refuses absurd files.
- **`immutable` + content hash** is safe only because the name is the hash of the bytes. Never serve mutable content with it.
- **A bug the real run found.** My unit tests (which skip the HTTP library) passed, but with `curl -H "Range: bytes=44-143"` the server answered `Content-Range: bytes 44-99/100` — two `Content-Range` headers and only 56 bytes. cpp-httplib itself slices any body whose status is 206 when the request has a `Range` header, so my already-sliced body was sliced a second time. Fix: when a handler returns 206, the transport clears the parsed ranges of that request so the response goes out as built (with a comment explaining the `const_cast`: httplib hands us its own non-const object as const). Regression test over a **real socket**: `ARangeResponseBuiltByAHandlerIsNotSlicedAgain`. Lesson: test through the real transport, not only the layer above it.

## 8. Run it

```powershell
cd backend
cmake --build --preset dev
ctest --preset dev                                   # 259 tests
.\build\dev\podclass_server.exe --port 8080
# after a lesson completes, take an audio_url from GET /api/v1/lessons/{id}
curl.exe -D - -o part.bin -H "Range: bytes=44-143" http://127.0.0.1:8080/api/v1/audio/<hash>.wav
```

## 9. Expected output

```text
HTTP/1.1 206 Partial Content
Content-Range: bytes 44-143/150258
Content-Length: 100
```

**What was actually run (Linux sandbox):** 259/259 tests (237 unit + 22 integration). Real server + fake LLM + real Kokoro: the full download was **byte-identical** to the file on disk (`cmp`) and detected as `RIFF WAVE, 16 bit, mono 24000 Hz`; `Range: bytes=44-143` returned exactly bytes 44–143 (identical to the file slice); `0-0`, `-50`, `150000-` gave correct 206s; `bytes=99999999-` → 416; matching `If-None-Match` → 304; unknown hash → 404. **Not run:** a browser `<audio>` element; Windows locally (CI). TSan was not re-run: the audio route holds no shared state.

## 10. Common problems

| Symptom | Fix |
| :--- | :--- |
| Player cannot seek | Response lacks `Accept-Ranges: bytes` or a proxy strips `Range` |
| 404 for a real file | The URL must be exactly `<64 hex>.wav` |
| 416 | The requested start is beyond the file size |
| Old audio after regenerating | Impossible by design: new bytes mean a new hash and URL |

## 11. Test the feature

`HttpRange.*` (6: closed, open, suffix, clamp, unsatisfiable, ignorable garbage), `AudioRoutes.*` (7: whole file + headers, 206 exact bytes, suffix/open-ended, 416, malformed ignored, 304, hostile names), `HttpServer.ARangeResponse...` (real socket).

## 12. How it connects to the next module

**Task 6:** write `API_SPECIFICATION.md` (every endpoint, event and error), a **restart-persistence test** (stop the server, start it again on the same data directory, the lesson and its audio are still there), and the Phase 3 review.

## 13. GitHub workflow

Commit: `feat(phase-3): audio endpoint with Range support`, pushed to `main`; check CI.

---

### Interview questions

1. *What do `206`, `416` and `304` mean?* → Partial content; range not satisfiable; not modified (client cache is valid).
2. *Why is `immutable` safe here?* → The URL is the SHA-256 of the bytes.
3. *Why 404 and not 400 for a malformed hash?* → It does not teach an attacker the format and keeps one answer for "not there".
4. *What did the real run catch that unit tests missed?* → The HTTP library re-sliced an already-ranged 206 body.
