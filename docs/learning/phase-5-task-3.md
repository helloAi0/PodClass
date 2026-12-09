# Phase 5, Task 3 — Tutor HTTP Endpoints and Answer Delivery

## 1. Concept
The browser cannot call C++ functions. It needs five small URLs: read the state, report a finished segment, interrupt, ask, resume. Each one **checks its input**, calls `TutorService`, and returns the **same JSON object**, so the client has one shape to learn. Answers are delivered by **polling** `GET .../tutor`.

## 2. Architecture
```mermaid
flowchart LR
    B["Browser"] -->|HTTP JSON| G["ApiGateway (rate limit, ids)"] --> R["tutor_routes"]
    R --> TS["TutorService (Task 2)"]
    R --> J["tutor_json"]
    B -->|"audio_url (Range)"| AU["audio_routes"]
```
`api/` still contains no HTTP-library code (the same rule as Phase 3).

## 3. Workflow
```
POST /interrupt  → 200 interrupted        POST /questions → 202 answering
GET /tutor (every ≥500 ms)  → …pending… → answers[0].status = ready, audio_url
GET /api/v1/audio/<hash>.wav (Range)      POST /resume    → 200 playing + resume_at
```

## 4. Technology
Existing router and gateway, nlohmann_json. **Why polling and not SSE for answers?** The lesson's event stream ends when the lesson ends, yet questions can be asked afterwards; polling also survives refresh and restart for free (the state is in the database). The cost is up to 500 ms of extra delay, small next to the seconds an answer takes. A tutor event stream can be added later without changing the JSON shape.

## 5. Files
```
src/api/tutor_routes.hpp/.cpp        the five routes
src/services/tutor_json.hpp/.cpp     one JSON shape for everything
src/services/answer_prompt.*         quick_action_question()
src/main.cpp                         builds TutorService, recover() at start, shutdown()
tests/unit/tutor_routes_test.cpp (10)   tests/integration/tutor_server_test.cpp (2, real sockets)
API_SPECIFICATION.md                 section 2b
```

## 6. Complete code
In the repository.

## 7. Important code explained
- **Validation first.** A lesson id must look like `lsn_` + 16 hex characters or the route answers 404 without touching the database. Numbers must be whole and in range (`offset_ms` ≤ 24 h); a float, string, negative or 99-billion index is a `400` with the standard error envelope.
- **Quick actions without typing.** `{"style":"simpler"}` stands for "Please explain this part more simply." A free question must be typed.
- **Status codes mean something.** `202` ask (work continues), `409` the move is not allowed now, `429` + `Retry-After` the answer queue is full (the student stays interrupted and may retry), `404` unknown lesson.
- **`Cache-Control: no-store`** on every tutor reply: a proxy or browser must never show a stale state.
- **A question is data** and is returned exactly as sent (tested with `</student_question>`, SQL and `<script>`; JSON escaping keeps it inert on the wire).
- **A test mistake worth remembering:** my first "unknown lesson" tests used a 32-character id, which is *malformed* here, so they passed without ever reaching the service. A real-socket test with a well-formed unknown id caught it. Check that a negative test fails for the reason you think.
- **A real-run finding:** my script polled every 100 ms and got `429`: the per-IP limit is 5 requests/s. Clients must poll at 500 ms or slower (documented).

## 8. Run
```powershell
cd backend
cmake --build --preset dev
ctest --preset dev -R "TutorRoutes|TutorServer"
.\build\dev\podclass_server.exe     # needs GEMINI_API_KEY in .env
```
Then (PowerShell; take an id from `POST /api/v1/lessons`):
```powershell
$id = "lsn_..."; $u = "http://127.0.0.1:8080/api/v1/lessons/$id/tutor"
Invoke-RestMethod -Method Post "$u/interrupt" -ContentType application/json -Body '{"segment_index":0,"offset_ms":1500}'
Invoke-RestMethod -Method Post "$u/questions" -ContentType application/json -Body '{"question":"Why is it multiplied?"}'
Invoke-RestMethod "$u"            # repeat until answers[0].status is "ready"
Invoke-RestMethod -Method Post "$u/resume" -ContentType application/json
```

## 9. Expected output
Real run (this sandbox, real Kokoro voice, scripted LLM): `GET tutor 200 playing` · `interrupt 200 interrupted {offset 900}` · `ask 202 answering` · `answer ready after ~8 s` (voice: 8.5 s of speech) · audio is a valid WAV (`RIFF`, 406,856 bytes) · `resume 200 playing {segment 1, offset 900}` · a second `resume` → `409 conflict` · quick action `example` → question "Please give me an example of this part." · double interrupt → `interrupted`, third turn `cancelled`. Each state change answered in about 1 ms.

## 10. Common problems
| Symptom | Cause |
| :--- | :--- |
| `429` while polling | faster than 5 requests/s per IP; poll every ≥500 ms |
| `409` on questions | interrupt first |
| `400 invalid_argument` on interrupt | float or negative number, or the body is not a JSON object |
| answer `failed` | the model's JSON was unusable or the provider is down; ask again |
| `404` for an id that exists | the id is not in the `lsn_` + 16 hex form |

## 11. Test
10 route tests (journey, quick action, free question must be typed, 12 bad bodies, wrong-state 409s, hostile question, double interrupt, unknown vs malformed ids) and 2 real-socket tests (full journey including the answer's audio, whole and by byte range; refusals as envelopes). Whole suite **347 tests**; 60 repeats of the new tests with no failures.

## 12. Connection to next module
**Task 4** builds the web UI on this: Interrupt button (the player pauses at once and sends the exact offset), the question box and quick-action chips, the answer card with its audio, and Resume. It polls `GET .../tutor` every 700 ms while an answer is pending.

## 13. GitHub workflow
Commit `feat(phase-5): tutor HTTP endpoints, answer delivery by polling, API spec`; push; check backend CI (Windows and Linux).

## Interview questions
1. *Why polling for answers?* → The lesson stream ends before questions stop; polling is stateless and restart-proof; the delay is small relative to answer time.
2. *What does 409 vs 400 vs 429 mean here?* → 409 right request, wrong moment; 400 malformed input; 429 too much work waiting, retry later.
3. *How did a real run improve the design?* → It revealed the 5 req/s limit versus naive fast polling, and that voice synthesis of the whole answer dominates the delay.

> **Update (Task 4):** the client is authoritative about where the student is. `SegmentFinished` and `Interrupt` accept any segment the server already has (`0 ≤ index < segments_ready`; while buffering also `== segments_ready`) and move the cursor there. The first version insisted on the segment the server thought was playing, which broke as soon as the student seeked.
