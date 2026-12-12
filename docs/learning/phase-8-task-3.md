# Phase 8, Task 3 — Storing podcasts and the script endpoints

## 1. Concept
An episode must survive a restart and be editable. So we store the episode (hosts, voices, status) and its script (one row per turn), and expose create, read, edit, change-voices, cancel and delete.

## 2. Architecture
`IPodcastRepository` (interface) <- `SqliteLessonRepository` (same database file, migration v4) <- `PodcastService` (background job + edit rules) <- `podcast_routes` (HTTP). Same layering as lessons.

## 3. Workflow
POST -> validate -> choose voices -> row `generating` -> job queue -> `PodcastEngine` (Task 2) -> script saved, row `ready`. Edits and voice changes only on `ready`. A failure or cancel is recorded once; a late cancel cannot undo a success.

## 4. Technology
SQLite via SQLiteCpp, cpp-httplib router, nlohmann::json. No new dependencies.

## 5. Files
`storage/podcast_repository.hpp`, additions to `storage/sqlite_lesson_repository.{hpp,cpp}` (tables `podcasts`, `podcast_turns`), `services/podcast_service.{hpp,cpp}`, `api/podcast_routes.{hpp,cpp}`, `util/ids` (`pod_...`), wiring in `main.cpp`. Tests: `podcast_repository_test`, `podcast_routes_test`.

## 6. Code
See the files. Migration v4 is appended; earlier migrations are untouched.

## 7. Important code explained
- Voices are stored with the episode, so changing the voice library later never changes an old episode.
- `replace_script` runs in one transaction (delete turns, insert turns, set title), so a half-saved script cannot exist.
- A script edit goes through the same `parse_script` as model output. Rule breaks give `422 invalid_script` with every problem (the model path uses 502 because the model is upstream; a person's edit is not).
- Changing a voice keeps the other hosts' voices and re-checks that all are different and speak the language.
- Malformed ids (`pod_` + 16 hex only) return 404 before any database call.

## 8. Run
`podclass_server --port 8080`, then `curl -XPOST localhost:8080/api/v1/podcasts -d '{"notes":"...","minutes":3}'` and `GET /api/v1/podcasts/{id}`. A model must be configured (Gemini key or a local model).

## 9. Expected output
`202` with an id, then the episode turns `ready` with a title, turns and per-role voices. Run against a fake model on the real server: create, ready, bad edit refused with problems, episode still there after restart.

## 10. Debug
- Status `failed`, code `parse_error`: the model's script broke a rule twice; read `error.message`.
- `400` on voices: two hosts share a voice (the student has `en-eli` by default; change the student too, or swap).
- `409` on edit: the episode is still generating or failed.

## 11. Test
456 unit and 26 integration tests pass under ASan/UBSan. New: repository (create, once-only transitions, edit, voices, list, remove, interrupted) and routes (happy path, chosen voices, 12 bad requests, failure record, 404s, edit, broken edit, voices, not-ready, list/delete).

## 12. Next module
Task 4 renders the script: one voice per turn, short pauses, one episode file, and `podcast.turn.ready` events. Honest limit: nothing has run against a real model yet.

## 13. GitHub
Commit "Phase 8 Task 3" on `main` after the secret scan.
