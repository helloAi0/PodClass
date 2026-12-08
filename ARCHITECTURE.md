# PodClass Architecture

This document turns the product model in [README.md](README.md) into concrete component boundaries, communication protocols, data contracts, and deployment topologies. Library and vendor choices are **deliberately left abstract** here; they are benchmarked and locked in Phase 0, Tasks 4–10 (`TECHNOLOGY_COMPARISON.md`, `TECH_STACK.md`).

---

## 1. Architectural Principles

| # | Principle | What it means in practice |
| :--- | :--- | :--- |
| P1 | **Thin client, smart server** | All AI calls, secrets, prompt construction, and tutor state live in the C++ backend. The client renders, records, and plays audio. |
| P2 | **Program to interfaces** | Every external capability (LLM, TTS, STT, OCR, storage) sits behind a C++ abstract interface, so vendors can be swapped or mocked in tests. |
| P3 | **Segments are the unit of everything** | Generation, synthesis, playback, interruption, bookmarking, and resume all operate on a `(lesson_id, segment_index)` pair. |
| P4 | **Cancellable by design** | Every long-running job carries a cancellation token. An interrupt stops work, not just playback. |
| P5 | **Untrusted input is data** | Uploaded text, OCR output, and transcripts are wrapped as quoted data in prompts and never concatenated as instructions. |
| P6 | **Progressive delivery** | The first segment plays while later segments are still being generated (time-to-first-audio matters more than total time). |

---

## 2. High-Level Component Diagram

```mermaid
flowchart TB
    subgraph Client["Client Layer — React + TypeScript (Web / PWA / Capacitor)"]
        UI["Lesson UI<br/>(input, transcript, display_text renderer)"]
        Player["Segment Audio Queue<br/>(Web Audio / HTMLAudioElement)"]
        Mic["Mic Recorder<br/>(MediaRecorder)"]
        Cam["Photo Capture / Upload"]
        LocalStore["Local Cache<br/>(IndexedDB: progress, audio)"]
    end

    subgraph Backend["Core Backend — Modern C++20"]
        GW["API Gateway<br/>(routing, auth, rate limit, validation)"]
        EE["Explanation Engine<br/>(prompt builder, JSON schema validation)"]
        TSM["Tutor State Machine<br/>(session, segment cursor, cancellation)"]
        POD["Podcast Studio<br/>(script generation, voice assignment, assembly)"]
        LF["Long-Form Planner<br/>(topic-aware chunking, sequential generation)"]
        JOB["Job Scheduler<br/>(worker pool, cancellation tokens)"]
        SSE["Event Stream Hub<br/>(Server-Sent Events)"]
        REPO["Repository Layer<br/>(SQLite → PostgreSQL)"]
        BLOB["Audio / Upload Store<br/>(filesystem → object storage)"]

        subgraph Ports["Provider Interfaces"]
            ILLM["ILLMProvider"]
            ITTS["ITTSEngine"]
            ISTT["ISTTEngine"]
            IOCR["IOCREngine"]
        end
    end

    subgraph External["Providers (selected in Phase 0, Tasks 4–10)"]
        CloudLLM["Cloud LLM APIs<br/>(free tier)"]
        LocalLLM["Optional Local LLM Runtime"]
        LocalTTS["Local C++ TTS"]
        LocalSTT["Local C++ STT"]
        OCRLib["OCR Engine"]
    end

    UI -- "REST (JSON)" --> GW
    Mic -- "REST multipart (audio)" --> GW
    Cam -- "REST multipart (image)" --> GW
    GW -- "SSE (segment events)" --> UI
    Player -- "HTTP GET (audio, Range)" --> GW
    UI <--> LocalStore
    UI --> Player

    GW --> EE
    GW --> TSM
    GW --> POD
    GW --> LF
    GW --> REPO
    GW --> BLOB
    EE --> JOB
    POD --> JOB
    LF --> JOB
    TSM --> JOB
    JOB --> SSE
    SSE --> GW

    JOB --> ILLM
    JOB --> ITTS
    GW --> ISTT
    GW --> IOCR
    JOB --> REPO
    JOB --> BLOB

    ILLM --> CloudLLM
    ILLM -.-> LocalLLM
    ITTS --> LocalTTS
    ISTT --> LocalSTT
    IOCR --> OCRLib
```

### Component responsibilities

| Component | Owns | Does **not** own |
| :--- | :--- | :--- |
| **API Gateway** | HTTP routing, request size limits, MIME sniffing, rate limiting, auth, error envelopes | Business logic |
| **Explanation Engine** | Prompt templates, level/style/language parameters, JSON-schema validation and repair of LLM output | Calling HTTP itself (delegates to `ILLMProvider`) |
| **Tutor State Machine** | Per-session state, current segment cursor, conversation history window, interrupt/resume transitions | Audio playback (client-side) |
| **Podcast Studio** | Multi-host script generation, speaker-to-voice mapping, turn synthesis, episode assembly | Voice model internals |
| **Long-Form Planner** | Splitting long material into topic-aware chunks, generating chunk *n+1* while chunk *n* plays | Persistence format |
| **Job Scheduler** | Bounded worker pool, job queue, cancellation tokens, timeouts, retries with backoff | What a job does |
| **Event Stream Hub** | Fan-out of job events to subscribed SSE connections, `Last-Event-ID` replay | Job execution |
| **Repository Layer** | SQL schema, migrations, transactions | File bytes |
| **Audio / Upload Store** | Content-addressed audio files and sanitised uploads | Metadata (in DB) |

---

## 3. Backend Internal Layering

```mermaid
flowchart LR
    subgraph L1["Transport"]
        HTTP["HTTP server<br/>+ SSE writer"]
    end
    subgraph L2["Application"]
        Ctrl["Controllers<br/>(one per resource)"]
        Svc["Services<br/>(Explanation, Tutor, Podcast, Library)"]
    end
    subgraph L3["Domain"]
        Model["Lesson · Segment · Session<br/>Podcast · Bookmark · Voice"]
        SM["TutorStateMachine"]
    end
    subgraph L4["Infrastructure"]
        Prov["Provider adapters<br/>(implement ILLMProvider, ITTSEngine, …)"]
        Db["SQLite / PostgreSQL repos"]
        Fs["File / object store"]
    end
    HTTP --> Ctrl --> Svc --> Model
    Svc --> SM
    Svc --> Prov
    Svc --> Db
    Svc --> Fs
```

Dependencies point **inwards**: the domain layer has no knowledge of HTTP, SQL, or vendors. This keeps the tutor logic unit-testable with mock providers.

### Provider interfaces (shape, not final code)

```cpp
// Sketch only — final signatures are fixed in Phase 2/3.
struct CancellationToken { bool is_cancelled() const; };

class ILLMProvider {
public:
    virtual ~ILLMProvider() = default;
    // Streams text chunks; returns full response. Must honour token.
    virtual Result<std::string> complete(const LlmRequest& req,
                                         const std::function<void(std::string_view)>& on_chunk,
                                         const CancellationToken& token) = 0;
};

class ITTSEngine {
public:
    virtual ~ITTSEngine() = default;
    virtual Result<AudioBuffer> synthesize(std::string_view spoken_text,
                                           const VoiceProfile& voice,
                                           const CancellationToken& token) = 0;
};

class ISTTEngine {
public:
    virtual ~ISTTEngine() = default;
    virtual Result<Transcript> transcribe(const AudioBuffer& audio,
                                          std::string_view language_hint) = 0;
};

class IOCREngine {
public:
    virtual ~IOCREngine() = default;
    virtual Result<OcrPage> recognize(const ImageBuffer& image) = 0; // per-region confidence
};
```

---

## 4. Communication Protocols

### Decision

| Interaction | Protocol | Reason |
| :--- | :--- | :--- |
| CRUD (lessons, library, bookmarks, voices, settings) | **REST + JSON** over HTTPS | Simple, cacheable, debuggable with `curl`. |
| File uploads (notes, photos, mic recordings) | **REST multipart/form-data** | Standard browser and mobile support; size limits enforced at the gateway. |
| Lesson / answer / podcast generation progress | **Server-Sent Events (SSE)** | Server→client push is all we need; plain HTTP, works through proxies, built-in reconnect with `Last-Event-ID`. |
| Interrupt / cancel | **REST `POST`** | Interrupts are rare discrete events; a normal request is enough and is idempotent. |
| Audio playback | **HTTP `GET` with Range** on segment audio files | Browser-native seeking, caching, and offline storage; no custom framing. |
| Real-time streaming STT (optional, Phase 7+) | **WebSocket** *(deferred)* | Only bidirectional low-latency audio needs it; MVP uses record-then-upload. |

### Why not WebSockets everywhere?

WebSockets give full-duplex communication, but PodClass traffic is overwhelmingly **request → stream of results**. SSE gives that over ordinary HTTP with automatic reconnection and event IDs, and the C++ side is just a long-lived chunked response. WebSockets would add connection-state management, custom heartbeats, and proxy configuration for no benefit until true live voice conversation is built.

### SSE event contract

```text
event: segment.ready
id: lsn_8f2c:3
data: {"lesson_id":"lsn_8f2c","index":3,"kind":"equation_walkthrough",
       "display_text":"$$\\theta := \\theta - \\alpha \\nabla_\\theta J(\\theta)$$",
       "spoken_text":"We update theta by subtracting alpha times the gradient of J.",
       "audio_url":"/api/v1/audio/9c1e…opus","duration_ms":7400}

event: lesson.completed
id: lsn_8f2c:done
data: {"lesson_id":"lsn_8f2c","segment_count":6}

event: job.failed
id: lsn_8f2c:err
data: {"code":"PROVIDER_TIMEOUT","retryable":true}
```

Event types: `segment.text`, `segment.ready` (text + audio), `answer.ready`, `podcast.turn.ready`, `lesson.completed`, `job.cancelled`, `job.failed`.

---

## 5. Key Sequence Flows

### 5.1 Paste-and-Listen (Modules A, D)

```mermaid
sequenceDiagram
    autonumber
    actor S as Student
    participant C as Client
    participant G as API Gateway
    participant E as Explanation Engine
    participant J as Job Scheduler
    participant L as ILLMProvider
    participant T as ITTSEngine
    participant DB as Repository

    S->>C: Paste notes, choose level / language / voice
    C->>G: POST /api/v1/lessons {source_text, level, language, voice_id}
    G->>G: Validate size, encoding, rate limit
    G->>DB: Insert lesson (status=generating)
    G-->>C: 202 Accepted {lesson_id, events_url}
    C->>G: GET /api/v1/lessons/{id}/events (SSE)
    G->>E: Build lesson job
    E->>J: Enqueue(job, token)
    J->>L: complete(prompt with source as quoted data)
    L-->>J: Streamed JSON segments
    loop For each validated segment k
        J->>T: synthesize(spoken_text_k, voice)
        T-->>J: AudioBuffer
        J->>DB: Save segment k + audio ref
        J-->>C: SSE segment.ready (k)
        C->>C: Enqueue audio, start playback if k is 0
    end
    J->>DB: status=ready
    J-->>C: SSE lesson.completed
```

### 5.2 Interrupt, Ask, Resume (Modules B, F)

```mermaid
sequenceDiagram
    autonumber
    actor S as Student
    participant C as Client
    participant G as API Gateway
    participant M as Tutor State Machine
    participant J as Job Scheduler
    participant L as ILLMProvider
    participant T as ITTSEngine

    Note over C: Segment k playing at 4.2 s
    S->>C: Tap Interrupt (or start speaking)
    C->>C: Pause audio immediately (local, no network wait)
    C->>G: POST /api/v1/sessions/{sid}/interrupt {segment_index:k, offset_ms:4200}
    G->>M: interrupt(k, 4200)
    M->>J: Cancel pending generation for this session
    M-->>C: 200 {state:"listening_for_question"}
    S->>C: Ask "Why do we subtract the gradient?"
    C->>G: POST /api/v1/sessions/{sid}/questions {text}
    G->>M: ask(question)
    M->>J: Enqueue answer job (context = segment k + recent history)
    J->>L: complete(answer prompt)
    L-->>J: Answer JSON
    J->>T: synthesize(answer.spoken_text)
    J-->>C: SSE answer.ready
    C->>C: Play answer, show "Resume lesson"
    S->>C: Resume
    C->>G: POST /api/v1/sessions/{sid}/resume
    G->>M: resume()
    M-->>C: 200 {segment_index:k, offset_ms:4200}
    C->>C: Continue segment k from 4.2 s
```

The client pauses **before** the network call so the student never hears audio continue after pressing Interrupt.

### 5.3 Photo-to-Notes (Module E)

```mermaid
sequenceDiagram
    autonumber
    actor S as Student
    participant C as Client
    participant G as API Gateway
    participant O as IOCREngine

    S->>C: Capture / upload photo
    C->>G: POST /api/v1/ocr (multipart image)
    G->>G: Check magic bytes, size, dimensions, strip EXIF, random filename
    G->>O: recognize(image)
    O-->>G: Text regions + confidence
    G-->>C: 200 {text, regions:[{bbox, text, confidence}]}
    C->>S: Highlight regions with confidence < threshold
    S->>C: Correct text, confirm
    Note over C: Confirmed text enters flow 5.1 as source_text
```

### 5.4 Podcast Studio (Module G)

```mermaid
sequenceDiagram
    autonumber
    actor S as Student
    participant C as Client
    participant P as Podcast Studio
    participant L as ILLMProvider
    participant T as ITTSEngine

    S->>C: Topic + 2 or 3 hosts + voices
    C->>P: POST /api/v1/podcasts
    P->>L: Generate script JSON [{speaker, text}]
    L-->>P: Script
    P-->>C: 200 script (editable)
    S->>C: Edit lines, approve
    C->>P: POST /api/v1/podcasts/{id}/render
    loop Each turn
        P->>T: synthesize(text, voice_of(speaker))
        P-->>C: SSE podcast.turn.ready
    end
    P->>P: Concatenate turns with short pauses → episode file
    P-->>C: SSE lesson.completed {episode_url}
```

---

## 6. Tutor State Machine

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Generating: create lesson
    Generating --> Playing: first segment ready
    Generating --> Failed: provider error (non-retryable)
    Playing --> Playing: segment k finished → k+1
    Playing --> Buffering: next segment not yet ready
    Buffering --> Playing: segment ready
    Playing --> Interrupted: interrupt(k, offset)
    Answering --> Interrupted: interrupt (cancels the answer job)
    Buffering --> Interrupted: interrupt(k, offset)
    Interrupted --> Answering: question received
    Interrupted --> Playing: resume without question
    Answering --> AnswerPlaying: answer.ready
    AnswerPlaying --> Interrupted: follow-up question
    AnswerPlaying --> Playing: resume(k, offset)
    Playing --> Completed: last segment finished
    Completed --> Answering: question after lesson
    Failed --> Generating: retry
    Completed --> [*]
```

**Invariants**

- Interrupting while an answer is being made cancels that answer job; a late result from a cancelled job is ignored (job ids only grow).
- Lesson generation keeps running while the student is interrupted; only the answer job is cancelled.
- Exactly one active job per session per kind (lesson generation, answer). A new interrupt cancels the previous answer job.
- `resume` always returns the stored `(segment_index, offset_ms)`; it never guesses.
- State transitions are persisted, so a page refresh restores the same state.

---

## 7. Data Model

```mermaid
erDiagram
    USER ||--o{ LESSON : owns
    USER ||--o{ PODCAST : owns
    USER ||--o{ SESSION : starts
    LESSON ||--|{ SEGMENT : contains
    LESSON ||--o{ SESSION : "played in"
    SESSION ||--o{ TURN : records
    SEGMENT ||--o{ BOOKMARK : marked
    USER ||--o{ BOOKMARK : creates
    PODCAST ||--|{ PODCAST_TURN : contains
    VOICE ||--o{ PODCAST_TURN : speaks
    VOICE ||--o{ LESSON : "default voice"

    USER {
        text id PK
        text display_name
        text preferred_language
        text level
    }
    LESSON {
        text id PK
        text user_id FK
        text title
        text source_hash
        text language
        text level
        text style
        text voice_id FK
        text status
        datetime created_at
    }
    SEGMENT {
        text lesson_id FK
        int  idx
        text kind
        text display_text
        text spoken_text
        text audio_ref
        int  duration_ms
    }
    SESSION {
        text id PK
        text lesson_id FK
        text state
        int  segment_cursor
        int  offset_ms
        datetime updated_at
    }
    TURN {
        text session_id FK
        int  seq
        text role
        text text
        int  anchored_segment
    }
    BOOKMARK {
        text id PK
        text user_id FK
        text lesson_id FK
        int  segment_idx
        int  offset_ms
        text note
    }
    PODCAST {
        text id PK
        text user_id FK
        text topic
        int  host_count
        text episode_ref
    }
    PODCAST_TURN {
        text podcast_id FK
        int  seq
        text speaker_role
        text voice_id FK
        text text
        text audio_ref
    }
    VOICE {
        text id PK
        text name
        text language
        text engine
        text licence
    }
```

Audio bytes are stored outside the database; `audio_ref` is a content hash, so identical `(spoken_text, voice)` pairs reuse the same file.

---

## 8. Lesson JSON Contract (LLM output)

The Explanation Engine asks the LLM for this shape and validates it against a JSON Schema before anything is synthesised. Invalid output triggers one repair attempt, then a `job.failed` event.

```json
{
  "title": "Gradient Descent",
  "language": "en",
  "level": "undergraduate",
  "segments": [
    {
      "kind": "introduction",
      "display_text": "Gradient descent finds the minimum of a function step by step.",
      "spoken_text": "Let's talk about gradient descent — a way to find the lowest point of a function, one small step at a time."
    },
    {
      "kind": "equation_walkthrough",
      "display_text": "$$\\theta := \\theta - \\alpha \\nabla_\\theta J(\\theta)$$",
      "spoken_text": "The update rule says: take theta, and subtract alpha times the gradient of the cost J with respect to theta."
    }
  ]
}
```

Allowed `kind` values: `introduction`, `intuition`, `definition`, `equation_walkthrough`, `worked_example`, `code_walkthrough`, `recap`, `quiz`.

---

## 9. Deployment Topologies

### 9.1 Topology A — Local Desktop Prototype (Phases 2–5)

```mermaid
flowchart LR
    subgraph PC["Windows 11 developer PC"]
        Browser["Browser<br/>localhost:5173 (Vite dev)"]
        Server["podclass-server.exe<br/>localhost:8080"]
        DB[("SQLite file")]
        Files[("./data/audio")]
        Models[("./models<br/>TTS / STT weights")]
    end
    Cloud["Cloud LLM API"]
    Browser -- "HTTP / SSE" --> Server
    Server --> DB
    Server --> Files
    Server --> Models
    Server -- "HTTPS (API key from .env)" --> Cloud
```

Everything except the LLM runs on one machine. Zero hosting cost; the fastest loop for learning and debugging.

### 9.2 Topology B — Cloud-Hosted Backend (Phase 10+)

```mermaid
flowchart LR
    Users["Browsers / PWA / Mobile apps"]
    CDN["Static hosting / CDN<br/>(frontend build)"]
    subgraph Host["Server or container host"]
        RP["Reverse proxy<br/>(TLS, gzip, SSE buffering off)"]
        Server["podclass-server<br/>(container)"]
    end
    PG[("PostgreSQL")]
    OBJ[("Object storage<br/>(audio, uploads)")]
    LLM["Cloud LLM API"]
    Users -- "HTTPS" --> CDN
    Users -- "HTTPS REST + SSE" --> RP --> Server
    Server --> PG
    Server --> OBJ
    Server --> LLM
```

The C++ server is stateless apart from in-memory job state; durable state sits in PostgreSQL and object storage, so more instances can be added behind the proxy. The proxy must disable response buffering for SSE routes.

### 9.3 Topology C — Mobile Client Packaging (Phase 10)

```mermaid
flowchart TB
    Src["frontend/ (React + TS)"] --> Build["vite build → dist/"]
    Build --> PWA["PWA<br/>(service worker, manifest)"]
    Build --> Cap["Capacitor sync"]
    Cap --> Android["Android project<br/>(built on Windows with Android Studio)"]
    Cap --> iOS["iOS project<br/>(requires macOS + Xcode)"]
    PWA & Android & iOS -- "HTTPS" --> API["Topology B backend"]
```

The mobile apps contain **no API keys** and no AI models by default; they talk to the backend exactly like the web client. Native plugins are used only for microphone, camera, background audio, and file access.

---

## 10. Trust Boundaries & Security Placement

```mermaid
flowchart LR
    subgraph Untrusted["Untrusted zone"]
        Client["Client app"]
        Upload["Uploaded files / photos / audio"]
        LLMOut["LLM output"]
    end
    subgraph Trusted["Trusted zone (backend)"]
        GW["Gateway validation"]
        Core["Services & state"]
        Secrets["Secrets (.env)"]
    end
    Client -- "TB1: every request validated" --> GW
    Upload -- "TB2: magic bytes, size, EXIF strip" --> GW
    LLMOut -- "TB3: JSON-schema validated, never executed" --> Core
    GW --> Core
    Secrets --> Core
```

| Boundary | Control |
| :--- | :--- |
| **TB1** Client → Gateway | Auth, rate limiting, request size caps, input schema validation |
| **TB2** Uploads → Gateway | Content-type sniffing, max size/dimensions, filename regeneration, metadata stripping |
| **TB3** LLM → Core | Strict schema validation, length caps, HTML/script sanitisation before rendering `display_text` |

Full threat model: [SECURITY_AND_PRIVACY.md](SECURITY_AND_PRIVACY.md).

---

## 11. Cross-Cutting Concerns

- **Cancellation** — `std::stop_token`-style tokens passed to every provider call; providers check them between chunks and abort HTTP requests.
- **Timeouts & retries** — per-provider timeouts; retries only for retryable errors (HTTP 429/5xx, network), with exponential backoff and jitter.
- **Caching** — audio keyed by `hash(spoken_text + voice_id + engine_version)`; lesson output keyed by `hash(source_text + params)`.
- **Observability** — structured JSON logs with `request_id`, `lesson_id`, `job_id`; timings for time-to-first-audio and per-provider latency.
- **Errors** — uniform envelope `{ "error": { "code", "message", "retryable" } }` on REST, `job.failed` on SSE.

---

## 12. Decisions Deferred to Later Tasks

| Open question | Resolved in |
| :--- | :--- |
| ~~Which C++ HTTP library~~ | ✅ **Decided:** cpp-httplib 0.69 (server + SSE + HTTPS client); see `TECH_STACK.md` §2.1, ADR 0005 |
| ~~Which cloud LLM free tier(s) and optional local runtime~~ | ✅ **Decided:** Gemini free tier (primary) → Groq (fallback) → llama.cpp `llama-server` (offline); see `TECHNOLOGY_COMPARISON.md` §1, ADR 0001 |
| ~~Which local TTS engine~~ | ✅ **Decided:** sherpa-onnx runtime + Kokoro (English) / Piper (Hindi) voices, Gemini TTS optional, browser fallback; see `TECHNOLOGY_COMPARISON.md` §2, ADR 0002 |
| ~~Which STT engine~~ | ✅ **Decided:** Groq Whisper (default) → sherpa-onnx local Whisper (offline) + Silero VAD; see `TECHNOLOGY_COMPARISON.md` §3, ADR 0003 |
| ~~Which OCR engine~~ | ✅ **Decided:** Gemini vision (default) + Tesseract 5 (offline and cross-check), mandatory student review; see `TECHNOLOGY_COMPARISON.md` §4, ADR 0004 |
| ~~Voice and model licences~~ | ✅ **Decided:** licence policy + verified inventory; Piper Hindi voice gated before Phase 6, local GGUF model before Phase 2; see `LICENCE_INVENTORY.md` |
| ~~JSON and SQLite libraries for C++~~ | ✅ **Decided:** nlohmann/json 3.12 + json-schema-validator; SQLiteCpp 3.3.3; see `TECH_STACK.md` §2.2 |
| Audio codec for segments (Opus vs MP3 vs WAV) | Phase 2 uses WAV (no encoder needed); final compressed format chosen in a Phase 3 spike after testing browser and mobile playback |
| ~~Authentication method for hosted deployment~~ | ✅ **Decided:** local mode bound to `127.0.0.1`, no login; hosted mode email + password (Argon2id) with HttpOnly session cookies; see `SECURITY_AND_PRIVACY.md` §6, ADR 0006 |
| Exact REST paths and payloads | Phase 3, `API_SPECIFICATION.md` |
