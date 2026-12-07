# API Specification — PodClass Backend v1

Status: **implemented through Phase 3** (health, lessons, events, cancel, audio). Later phases add endpoints under the same `/api/v1` prefix (tutor, voices, images, STT, podcasts, long-form). Everything below is covered by automated tests and was exercised against a real server (see [docs/PHASE_3_REVIEW.md](docs/PHASE_3_REVIEW.md)).

Base URL (development): `http://127.0.0.1:8080`. The server binds to loopback by default; exposing it is a deliberate `--host` choice. There is **no authentication yet** (ADR 0006, Phase 10): do not expose the port to a network.

## 1. Conventions

| Topic | Rule |
| :--- | :--- |
| Format | JSON (`application/json`) except audio (`audio/wav`) and the event stream (`text/event-stream`) |
| Request body | Must be `application/json` when present, ≤ **1 MiB** |
| Request id | Every response carries `X-Request-Id`; errors repeat it as `request_id` |
| Rate limit | Token bucket **per client IP**: burst 30, refill 5/s → `429` + `Retry-After` |
| Security headers | `X-Content-Type-Options: nosniff`; JSON responses `Cache-Control: no-store` |
| Ids | Lessons: `lsn_` + 16 lowercase hex. Anything else is `404`, never reaches the database |
| Time | Unix seconds (`created_at`, `updated_at`) |
| Secrets | API keys live only in the server's environment; no endpoint accepts or returns one |

### Error envelope (all non-2xx JSON responses)

```json
{"error":{"code":"not_found","message":"no such lesson","retryable":false,"request_id":"req_414d8bc9"}}
```

| HTTP | `code` | Meaning | `retryable` |
| :--- | :--- | :--- | :--- |
| 400 | `invalid_argument` | Bad JSON, wrong field type, empty/oversized notes, unsupported language or level | false |
| 404 | `not_found` | Unknown or malformed id / audio name; unknown route | false |
| 405 | `method_not_allowed` | Route exists, method does not (`Allow` header lists the right ones) | false |
| 409 | `conflict` | Lesson already finished (cancel) | false |
| 413 | `payload_too_large` | Body over 1 MiB | false |
| 415 | `unsupported_media_type` | Body is not `application/json` | false |
| 422 | `content_blocked` | The LLM provider refused the content | false |
| 429 | `rate_limited` | Too many requests, job queue full, or too many open event streams | true |
| 500 | `internal` | Unexpected server error (text is never leaked) | false |
| 502 | `provider_unavailable`, `parse_error` | Upstream LLM down or answered unusably | true / false |
| 504 | `timeout` | Upstream LLM timed out | true |

(Failures that happen *after* a lesson was accepted are not HTTP errors: the lesson ends with `status: "failed"` and an `error` object using the same codes.)

## 2. Endpoints

### `GET /api/v1/health`

```json
{"status":"ok","service":"podclass","build":"PodClass 0.1.0 (GNU 13.3.0, C++20)","uptime_seconds":42}
```

### `POST /api/v1/lessons` — start a lesson → `202 Accepted`

Request:

```json
{"notes":"Ohm's law: V = I R ...", "language":"en", "level":"school"}
```

| Field | Required | Values | Default |
| :--- | :--- | :--- | :--- |
| `notes` | yes | 1–20,000 **characters** (Unicode), treated strictly as data | — |
| `language` | no | `en`, `hi`, `hinglish` | `en` |
| `level` | no | `school`, `undergraduate`, `postgraduate` | `undergraduate` |

Response `202`, header `Location: /api/v1/lessons/lsn_0145f7a56798accc`:

```json
{"id":"lsn_0145f7a56798accc","status":"generating","links":{"self":"/api/v1/lessons/lsn_0145f7a56798accc"}}
```

Errors: `400`, `413`, `415`, `429` (queue full: `Retry-After: 5`, nothing stored). The notes themselves are **not stored**.

### `GET /api/v1/lessons/{id}` — the lesson (poll, or read after the stream)

```json
{
  "id":"lsn_0145f7a56798accc", "status":"completed",
  "title":"Ohm's law", "language":"en", "level":"school",
  "error":null, "created_at":1796639000, "updated_at":1796639005,
  "segments":[
    {"index":0,"kind":"introduction","display_text":"Ohm's law",
     "spoken_text":"Let's see how voltage, current and resistance connect.",
     "audio_url":"/api/v1/audio/<64 hex>.wav","duration_ms":3130},
    {"index":1,"kind":"equation_walkthrough","display_text":"$$V = I R$$",
     "spoken_text":"Voltage equals current times resistance.","audio_url":"...","duration_ms":2610}
  ]
}
```

- `status`: `generating` → `completed` | `failed` | `cancelled`. Segments appear one by one while `generating`.
- `display_text` is what to show (LaTeX/code allowed); `spoken_text` is plain words only (what was voiced).
- `audio_url` is `null` when no voice exists for the lesson's language (text-only lesson, e.g. Hindi before Phase 6).
- `error` is `{"code","message"}` when `failed`, else `null`. A lesson interrupted by a server crash becomes `failed` with `code: "cancelled"` at the next start.

### `GET /api/v1/lessons?limit=20&offset=0` — newest first

```json
{"lessons":[{"id":"lsn_...","status":"completed","title":"Ohm's law","language":"en","level":"school","created_at":1796639000,"segment_count":3}],"limit":20,"offset":0}
```

`limit` and `offset` must be integers, `limit` 1–200 and `offset` ≥ 0, otherwise `400`.

### `GET /api/v1/lessons/{id}/events` — live progress (Server-Sent Events)

Headers: `Content-Type: text/event-stream`, `Cache-Control: no-cache`, `X-Accel-Buffering: no`.

```text
retry: 3000

id: 1
event: lesson.title
data: {"title":"Ohm's law"}

id: 2
event: segment.ready
data: {"index":0,"kind":"introduction","display_text":"...","spoken_text":"...","audio_url":"/api/v1/audio/<hash>.wav","duration_ms":3130}

: keepalive

id: 5
event: lesson.completed
data: {"status":"completed","title":"Ohm's law","segment_count":3}
```

| Event | When | `data` |
| :--- | :--- | :--- |
| `lesson.title` | once, if the lesson has a title | `{"title"}` |
| `segment.ready` | after each segment is stored | same object as in `GET /lessons/{id}` `segments[]` |
| `lesson.completed` | terminal | `{"status":"completed","title","segment_count"}` |
| `lesson.failed` | terminal | `{"status":"failed","error":{"code","message"}}` |
| `lesson.cancelled` | terminal | `{"status":"cancelled"}` |

- `id` counts 1, 2, 3 … **per lesson**. To resume, reconnect with `Last-Event-ID: <n>` (browsers do this automatically) or `?last_event_id=<n>`; you receive events after `n` only.
- A lesson no longer in memory (old, or after a server restart) is replayed from the database with **the same ids and data** as the live stream.
- A `: keepalive` comment is sent every 15 s when nothing happens. The stream ends after the terminal event, or when the server stops.
- At most **8 streams** may be open at once; the 9th gets `429`. `404` for an unknown id.
- Browser example: `const es = new EventSource(url); es.addEventListener("segment.ready", e => show(JSON.parse(e.data)));` — close it on a terminal event, or `EventSource` will reconnect.

### `POST /api/v1/lessons/{id}/cancel` → `202 Accepted`

No body needed. `{"id":"lsn_...","status":"cancelling"}`. The lesson ends as `cancelled` (event `lesson.cancelled`); no further LLM or voice calls are made. `404` unknown; `409` already finished.

### `GET /api/v1/audio/{hash}.wav` — a segment's audio

`{hash}` is the SHA-256 of the file's bytes (64 lowercase hex), taken from `audio_url`. Format today: **WAV, PCM 16-bit, mono, 24 kHz**.

| Request | Response |
| :--- | :--- |
| plain | `200`, whole file, `Accept-Ranges: bytes` |
| `Range: bytes=44-143` | `206`, `Content-Range: bytes 44-143/150258`, exactly those bytes |
| `Range: bytes=900-` / `bytes=-100` | to the end / the last 100 bytes |
| `Range` beyond the file | `416`, `Content-Range: bytes */size` |
| malformed or multi-range `Range` | ignored → `200` whole file |
| `If-None-Match: "<hash>"` | `304`, no body |
| unknown / malformed name | `404` |

Headers: `Content-Type: audio/wav`, `ETag: "<hash>"`, `Cache-Control: public, max-age=31536000, immutable` (safe: the URL *is* the content hash).

## 3. Limits at a glance

| Limit | Value |
| :--- | :--- |
| Body size | 1 MiB |
| Notes length | 20,000 characters |
| Segments per lesson | 3–12 (enforced by the lesson schema) |
| Lessons generated at once / waiting | 2 / 16 |
| Open event streams | 8 |
| Requests per IP | burst 30, 5/s |

## 4. Not yet available

Tutor Q&A, voices, image upload, STT, podcasts, long-form, authentication and per-user ownership (Phases 4–10). Compressed audio (Opus/MP3) is a later optimisation; clients should rely on `Content-Type`, not on the extension, when it arrives.
