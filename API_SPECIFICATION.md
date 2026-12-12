# API Specification — PodClass Backend v1

Status: **implemented through Phase 5, Task 3** (health, lessons, events, cancel, audio, tutor). Later phases add endpoints under the same `/api/v1` prefix (tutor, voices, images, STT, podcasts, long-form). Everything below is covered by automated tests and was exercised against a real server (see [docs/PHASE_3_REVIEW.md](docs/PHASE_3_REVIEW.md)).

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

### `GET /api/v1/voices` — the voice library

`200`, `Cache-Control: no-store`:

```json
{"voices":[{"id":"hi-asha","name":"Asha","language":"hi","description":"Friendly female Hindi voice",
            "default_speed":0.95,"engine":"kokoro-multi-lang-v1.0","available":false}],
 "default_voice":{"en":"en-maya","hi":"hi-asha"}}
```

`available` is false when the running server cannot speak that voice's language (no speech model, or no Hindi support); the app greys the voice out. Speaker numbers and licence keys are not exposed. Hinglish lessons use the `hi` voices.

### `GET /api/v1/voices/{id}/preview` — hear a voice

`200` `{"voice":"hi-asha","audio_url":"/api/v1/audio/<hash>.wav","duration_ms":4626}`: the persona says one fixed sentence from the library (never user input). The first call per voice synthesises (synchronously), later calls reuse the stored audio. `404` unknown voice; `502 provider_unavailable` if the server has no speech model or cannot speak that language (check `available` in `GET /voices` first).

### `POST /api/v1/lessons` — start a lesson → `202 Accepted`

Request:

```json
{"notes":"Ohm's law: V = I R ...", "language":"en", "level":"school", "voice":"en-maya"}
```

| Field | Required | Values | Default |
| :--- | :--- | :--- | :--- |
| `notes` | yes | 1–20,000 **characters** (Unicode), treated strictly as data | — |
| `voice` | no | an `id` from `GET /voices` that speaks the lesson's language (`hi` voices also speak `hinglish`). Unknown id or wrong language → `400`, nothing is stored | the language's default voice (`en-maya`, `hi-asha`) |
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
  "title":"Ohm's law", "language":"en", "level":"school", "voice":"en-maya",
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

## 2b. Tutor (interrupt, ask, resume)

All under `/api/v1/lessons/{id}/tutor`. Every reply is the same JSON object (below) with `Cache-Control: no-store`. The server remembers the state, so a page refresh can read it again with `GET`. Malformed ids and unknown lessons: `404`.

```json
{ "state": "answering",
  "current_segment": 1, "segments_ready": 3,
  "generation_finished": true, "generation_failed": false,
  "resume_point": {"segment_index": 1, "offset_ms": 900},
  "active_answer": 1,
  "answers": [ { "id": 1, "question": "Why?", "style": "free", "status": "pending",
                 "about": {"segment_index": 1, "offset_ms": 900},
                 "display_text": "", "spoken_text": "", "audio_url": null,
                 "duration_ms": 0, "error": null } ],
  "resume_at": {"segment_index": 1, "offset_ms": 900} }   // only in the reply to .../resume
```

`state` is one of `idle, generating, playing, buffering, interrupted, answering, answer_playing, completed, failed`. An answer `status` is `pending | ready | failed | cancelled`; when `ready`, `display_text` (may hold LaTeX), `spoken_text` and `audio_url` (same file route as segments, `null` if no voice) are filled.

| Request | Body | Reply |
| :--- | :--- | :--- |
| `GET .../tutor` | none | `200` state + all answers (**poll this for answers**) |
| `POST .../tutor/segment-finished` | `{"index": n}` | `200`; `409` if nothing is playing; `400` unless `n` is a segment the server already has. **The client is authoritative about where the student is**: after jumping around, any existing segment index is accepted and becomes the current one |
| `POST .../tutor/interrupt` | `{"segment_index": n, "offset_ms": ms}` | `200`, state `interrupted`, place stored. Any existing segment index is accepted (the student may have jumped); `400` for a segment that does not exist yet (while buffering, the next not-yet-made segment is allowed). Interrupting again while already interrupted is accepted and changes nothing. Interrupting while an answer is being made **cancels that answer** |
| `POST .../tutor/questions` | `{"question": "...", "style": "free"}` | `202`, state `answering`. `style` is `free` (default), `simpler`, `deeper`, `example` or `quiz`; for the four quick-action styles `question` may be omitted. `409` unless interrupted (or the lesson is finished); `400` for an empty or over-2000-byte question; `429` + `Retry-After: 5` if too many answers are waiting (you stay interrupted) |
| `POST .../tutor/resume` | none | `200`, state `playing` (or `completed` after a question asked after the lesson) and `resume_at` = exactly the stored place; `409` if not interrupted / answering |

- Numbers must be whole: `segment_index` 0..1000, `offset_ms` 0..86,400,000. Floats, strings and negatives give `400`.
- A question is **data**: it is stored and returned exactly as sent, and never changes the tutor's rules.
- **Polling:** answers appear within seconds (the voice takes roughly as long as the answer lasts on a CPU). Poll `GET .../tutor` every 500 ms or slower: the per-IP limit is 5 requests/s (burst 30), and a faster loop gets `429`.
- Late results of a cancelled answer are discarded: after an interrupt you never get that answer played.

## 3. Limits at a glance

| Limit | Value |
| :--- | :--- |
| Body size | 1 MiB |
| Notes length | 20,000 characters |
| Segments per lesson | 3–12 (enforced by the lesson schema) |
| Lessons generated at once / waiting | 2 / 16 |
| Open event streams | 8 |
| Answers made at once / waiting | 2 / 8 |
| Question length | 2,000 bytes |
| Requests per IP | burst 30, 5/s |

## 4. Not yet available

Image upload is section 2c. Voices, STT, podcasts, long-form, authentication and per-user ownership (Phases 4–10). Compressed audio (Opus/MP3) is a later optimisation; clients should rely on `Content-Type`, not on the extension, when it arrives.

## 2c. Photo upload (Phase 7)

- `POST /api/v1/images` — body is the raw image (`Content-Type: image/jpeg` or `image/png`, not multipart), at most 8 MiB. The type is decided from the bytes; the header must agree. Metadata (EXIF/GPS, XMP, comments, text chunks) and any bytes after the image are removed before storing.
  `201 {"id":"img_<16 hex>","format","width","height","bytes","exif_orientation","removed_bytes","links":{"self"}}`. Errors: `400` not a JPEG/PNG, damaged, smaller than 16 px, over 10000 px or 40 megapixels, or type mismatch; `413` over 8 MiB; `415` other media type; `429` photo store full.
- `GET /api/v1/images/{id}` — the cleaned photo (`no-store`). `404` for unknown or malformed ids.
- `DELETE /api/v1/images/{id}` — `204`, also when already gone.
- `exif_orientation` (1–8) is reported because the stored file no longer carries it; the image itself is not rotated.

### Spoken questions: `/api/v1/stt`

- `GET /api/v1/stt` → `{"available":bool,"languages":["en","hi"]}`; the app shows the microphone only when available.
- `POST /api/v1/stt[?language=en|hi]` — body is a WAV file (`Content-Type: audio/wav`): **16 kHz, mono, 16-bit PCM, at most 60 s** (the web app encodes this itself). `200 {"text","language","duration_ms","engine"}`; `text` may be empty when nothing was understood. Errors: `400` wrong WAV shape/too long/unsupported language, `413`, `415`, `502` engine failed, `503` no speech-to-text model installed. The audio is processed in memory and not stored.

### Reading a photo: `POST /api/v1/images/{id}/ocr`

Optional JSON body `{"language":"en"|"hi"|"hinglish"}` (a hint only) and optional query `?orientation=1..8` (the `exif_orientation` returned by the upload, so a rotated phone photo is read upright).
`200 {"image","engine","needs_review_count","blocks":[{"kind":"text|heading|math|code|list","text","confidence":0..1,"needs_review":bool,"box":{"x","y","width","height"}?}]}`.
`confidence` is the model's own estimate, not a calibrated probability. `needs_review` is true for low confidence (< 0.75), anything the reader marked uncertain, `[?]` in the text, and every `math` block. The text is a suggestion: show it to the student for confirmation before it is taught. Errors: `400` bad body, `404` unknown image, `502` the model failed, `503` no vision-capable model configured.

## 2d. Podcast studio (Phase 8)

An episode is made in two background steps: the script (`POST /podcasts`), then the audio (`POST /podcasts/{id}/render`).

| Method and path | What it does |
| :--- | :--- |
| `POST /api/v1/podcasts` | Body `{"notes","language":"en"\|"hi","hosts":2\|3,"minutes":1-30,"voices":{"presenter","expert","student"}}` (all but `notes` optional; `hosts` default 3, `minutes` default 5; voices left out get the default for that role). `202` with `{"id","status":"generating","links"}` and a `Location` header. `400` for bad input or voices (unknown, wrong language, two hosts with the same voice). `429` when the queue is full. |
| `GET /api/v1/podcasts/{id}` | The episode: `status` (`generating`, `ready`, `failed`, `cancelled`), `title`, `hosts`, `minutes`, `voices`, `turns` (`index`, `speaker`, `text`), `word_count`, `error`. Poll while `generating`. |
| `GET /api/v1/podcasts?limit=20&offset=0` | Newest first, with `turn_count`. |
| `PUT /api/v1/podcasts/{id}/script` | Replace the script of a `ready` episode with `{"title","language","turns":[{"speaker","text"}]}`. Same rules as generated scripts. `422 invalid_script` lists every problem and the old script stays; `409` if the episode is not ready. |
| `PUT /api/v1/podcasts/{id}/voices` | Change one or more voices (`{"expert":"en-daniel"}`); the rest stay. `400` if the result would give two hosts one voice. `409` if not ready. |
| `POST /api/v1/podcasts/{id}/cancel` | `202`; `409` if it already finished. |
| `DELETE /api/v1/podcasts/{id}` | `204`; `409` while generating (cancel first). |

Speakers are `presenter`, `expert` and (3-host episodes) `student`. Ids are `pod_` plus 16 hex characters; other shapes give `404` without touching the database.

### Voicing an episode

| Method and path | What it does |
| :--- | :--- |
| `POST /api/v1/podcasts/{id}/render` | Voices every turn with its host's voice and joins the turns into one episode (400 ms pause between speakers). `202` with a link to the events. `409` if the script is not ready or the episode is already being voiced. `503 voice_unavailable` if this server has no voice for the language. `429` if the render queue is full. |
| `POST /api/v1/podcasts/{id}/render/cancel` | `202`; `409` if nothing is being voiced. |
| `GET /api/v1/podcasts/{id}/events` | Server-Sent Events, same format and resume rules as lesson events (`Last-Event-ID`, replay from the database after a restart, at most 8 open streams). |

`GET /api/v1/podcasts/{id}` now also has `audio` (`status`: `none`, `rendering`, `done`, `failed`, `cancelled`; `url`, `duration_ms`, `error`) and, per turn, `audio_url` and `duration_ms` (`null` until voiced). `audio.status` goes back to `none` when the script or a voice is edited, because the old episode no longer matches.

| Event | When | `data` |
| :--- | :--- | :--- |
| `podcast.turn.ready` | after each turn is voiced (or reused) | `{"index","speaker","audio_url","duration_ms","reused"}` |
| `podcast.rendered` | terminal | `{"status":"rendered","audio_url","duration_ms","turn_count"}` |
| `podcast.failed` | terminal | `{"status":"failed","error":{"code","message"}}` |
| `podcast.cancelled` | terminal | `{"status":"cancelled"}` |

Audio files (every turn and the finished episode) are fetched with `GET /api/v1/audio/{hash}.wav` (cacheable, Range requests supported), so playing and downloading need no extra endpoint. After an edit only the changed turns are voiced again (`reused: true` for the rest); changing a voice voices everything again. Edits, voice changes and delete are refused (`409`) while an episode is being voiced.

## 2e. Library: deleting saved items

| Endpoint | Behaviour |
| :--- | :--- |
| `DELETE /api/v1/lessons/{id}` | `200 {"deleted":"lsn_...","audio_files_removed":n,"audio_files_kept":m}`. Removes the lesson, its segments, its tutor questions and answers, and their audio files. `404` unknown or malformed id; `409` while the lesson is still being generated or a tutor answer is being prepared. |
| `DELETE /api/v1/podcasts/{id}` | Same answer shape; removes the script, every turn's audio and the finished episode. `409` while being written or voiced. |

Audio files are shared by content hash, so a file is deleted only when no other lesson, answer, podcast turn or episode still uses it (`audio_files_kept` counts those). Deleting twice answers `404`.
