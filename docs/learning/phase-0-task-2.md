# Phase 0, Task 2 — High-Level Architecture (ARCHITECTURE.md)

Study notes in the 13-step teaching format.

---

## 1. The concept — "What is an architecture document for?"

Task 1 said **what** PodClass does. Task 2 says **which part does what, how parts talk, and where they run**. A good architecture lets you answer, before writing code: *If I swap the LLM vendor, which files change?* (Only one adapter.) *If the student interrupts, what stops?* (Audio on the client, and the job on the server.)

## 2. The architecture in one picture

Client (React) → **REST** for requests, **SSE** for streaming results, **HTTP GET** for audio → **C++ backend** (Gateway → Services → Job Scheduler → Provider Interfaces) → cloud or local AI engines.

Six principles drive everything: thin client, program to interfaces, segments as the unit, cancellable by design, untrusted input is data, progressive delivery.

## 3. The workflows documented

Four sequence diagrams: Paste-and-Listen, Interrupt/Ask/Resume, Photo-to-Notes, and Podcast Studio. Plus a **state machine** for the tutor session, an **ER diagram** for the database, and three **deployment topologies**.

## 4. Key technology decisions and *why*

| Decision | Why | Alternative rejected |
| :--- | :--- | :--- |
| **SSE** for generation progress | One-way server push over plain HTTP, auto-reconnect with `Last-Event-ID`, proxy-friendly | WebSockets: full-duplex isn't needed yet; extra state and heartbeats |
| **REST POST** for interrupt | Interrupts are rare, discrete, idempotent | Sending interrupts over a socket |
| **HTTP GET + Range** for audio | Browser-native seeking, caching, offline storage | Streaming raw audio over SSE/WS |
| **Job Scheduler with cancellation tokens** | Interrupt must stop expensive LLM/TTS work, not just playback | Fire-and-forget threads |
| **Content-hashed audio** | Same text + voice → reuse file, saves TTS cost | Regenerate every time |
| **Layered backend, dependencies point inward** | Domain logic testable with mock providers | Controllers calling vendor SDKs directly |

## 5–6. Files created

```text
PodClass/
├── ARCHITECTURE.md                    # 12 Mermaid diagrams + contracts
└── docs/learning/phase-0-task-2.md    # these notes
```

## 7. The important parts explained

1. **Tutor State Machine** — states `Idle → Generating → Playing ⇄ Buffering → Interrupted → Answering → AnswerPlaying → Playing … → Completed`. Invariant: one active job per session per kind; `resume` returns the *stored* position, never a guess; state is persisted so refresh restores it.
2. **Client pauses before calling the server** — so audio stops instantly regardless of network latency. Good UX detail to mention in interviews.
3. **Lesson JSON contract** — LLM must return `{title, segments:[{kind, display_text, spoken_text}]}`; it is schema-validated, given one repair attempt, else `job.failed`.
4. **Trust boundaries** — TB1 client→gateway (validation, rate limit), TB2 uploads (magic bytes, EXIF strip, random filename), TB3 LLM output (schema-validated, sanitised before rendering, never executed).
5. **Deployment topologies** — A: everything local on Windows except the LLM; B: containerised stateless server + PostgreSQL + object storage behind a TLS proxy (SSE buffering off); C: one React build → PWA + Capacitor Android (Windows) + iOS (macOS only), no keys in apps.

## 8–9. Running it

Open `ARCHITECTURE.md` on GitHub — Mermaid diagrams render automatically. Locally in VS Code, install a Mermaid preview extension.

## 10. Common problems

- **Mermaid sequence diagram parse error** — a `;` inside a message is treated as a line break. Use commas. (This happened while writing this task and was fixed.)
- **SSE stops arriving behind nginx** — reverse proxies buffer responses; disable buffering for SSE routes (e.g. `X-Accel-Buffering: no`).

## 11. Testing

All 12 diagrams were rendered with the Mermaid CLI (`mmdc`) and every one parsed successfully.

## 12. What comes next

**Phase 0, Task 3** builds on this: the remaining Phase 0 documents (plan, tech comparison, tech stack, security, licences) fill in the "Decisions Deferred" table at the end of `ARCHITECTURE.md`.

## 13. Git workflow

Committed to the Phase 0 branch with message `docs(phase-0): add architecture document with Mermaid diagrams`.

---

### Likely interview questions from this task

- *Why SSE over WebSockets?* — Traffic is request → stream of results. SSE is plain HTTP, reconnects automatically, and is simpler on the C++ side. WebSockets are reserved for future live bidirectional voice.
- *How does interruption avoid wasted compute?* — Every job carries a cancellation token; providers check it between chunks and abort HTTP calls.
- *How would you scale the backend?* — Server keeps no durable state in memory; PostgreSQL + object storage hold it, so add instances behind the proxy.
- *How do you stop prompt injection from uploaded notes?* — Source is passed as quoted data, never as instructions, and LLM output is schema-validated and never executed.
- *What's the unit of work?* — The segment, identified by `(lesson_id, segment_index)`: generation, audio, playback, bookmarks and resume all use it.
