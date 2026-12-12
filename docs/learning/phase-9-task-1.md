# Phase 9, Task 1 — Deleting saved items completely

## 1. Concept
"Delete" must mean delete: the row, the tutor answers that belong to it, and the audio files. The catch is that audio files are named by the hash of their bytes, so two lessons that contain the same sentence share one file. Deleting a lesson must not break the other one.

## 2. Architecture
`LibraryService` deletes in this order: read the item and its audio hashes -> refuse if it is still being made -> delete the rows (foreign keys cascade to segments, tutor turns, podcast turns) -> for each hash, ask `IAudioUsage::audio_in_use` -> delete the file only if the answer is no. `AudioStore::remove` does the file deletion and accepts only a 64-hex hash plus a safe extension, so a path can never leave the audio folder.

## 3. Workflow
`DELETE /api/v1/lessons/{id}` or `/podcasts/{id}` -> `200 {"deleted","audio_files_removed","audio_files_kept"}`. Unknown id: `404`. Still generating, voicing, or waiting for a tutor answer: `409`.

## 4. Technology
SQLite (`ON DELETE CASCADE`, one `EXISTS` query across four tables), `std::filesystem::remove`.

## 5. Files
`storage/audio_usage.hpp`, `storage/audio_store.{hpp,cpp}` (`remove`), `storage/sqlite_lesson_repository.*` (`audio_in_use`), `services/library_service.*`, `api/library_routes.*` (the old podcast DELETE moved here), `tests/unit/library_test.cpp`.

## 6. Complete code
See the files above (about 250 lines).

## 7. Important code explained
The files are removed AFTER the rows. If the process dies in between, a few orphan files remain (wasted disk, nothing broken); the opposite order could leave rows pointing at missing audio. A mutex serialises deletions so two deletes cannot both decide a shared file is theirs.

## 8. Run
`curl -X DELETE http://127.0.0.1:8080/api/v1/lessons/lsn_...`

## 9. Expected output
Real server, real Kokoro: a lesson (3 audio files) and a rendered 6-turn podcast (9 files) -> 12 files on disk. Delete the podcast: 9 removed, 3 left. Delete the lesson: 3 removed, 0 left, `GET` answers `404`.

## 10. Debug common problems
- Audio still on disk after delete -> another row still uses that hash (`audio_files_kept` > 0), or the file was written by a voice preview (previews are not tracked).
- `409` on a lesson that looks finished -> a tutor answer is pending; wait or cancel.

## 11. Test
7 new unit tests (shared files kept, last user removes it, pending answers refused, podcast episode and turns removed, route statuses, `AudioStore::remove` rejects `../`). 482 unit + 26 integration pass under ASan/UBSan.

## 12. Connection to next module
Bookmarks and playback progress (Task 4) will also cascade from lessons, so "delete removes bookmarks" is a foreign key, not extra code. Long-form sessions (Tasks 2-3) are made of lessons and reuse this deletion.

## 13. GitHub workflow
Commit "Phase 9 Task 1: delete lessons and podcasts with their audio" to `main`.

## Honest limits
- Voice-preview audio is cached in memory and not tracked in the database; if a preview's bytes were identical to a lesson's audio, deleting that lesson would remove the preview file (it would be regenerated only after a restart). Practically impossible but not guarded.
- The check-then-delete is protected against other deletes, not against a new lesson that stores the identical file in the same instant.
- A lesson deleted while a tutor answer is in flight is refused (409), but a podcast render started after the check is blocked only by the existing status check.
