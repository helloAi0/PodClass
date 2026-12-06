# Phase 3, Task 2 — Persistence: SQLite Repository and Content-Hashed Audio Store

Study notes in the 13-step teaching format.

---

## 1. The concept — "Remember things, safely"

Until now a lesson existed only while a program ran. The server must **remember** lessons across restarts, list them, and serve their audio later. Two stores:

1. **A database (SQLite)** for structured data: lesson, status, title, segments.
2. **A file store** for audio, where each file is named by the **SHA-256 hash of its bytes**.

Three ideas carry the task:
- **Repository pattern.** Code asks an interface (`ILessonRepository`) to "get lesson X". Whether SQLite or PostgreSQL answers is hidden, so the move to PostgreSQL later changes one class.
- **Migrations.** The database file has a version number. On start the program upgrades it step by step, and refuses a file from a *newer* program rather than damage it.
- **Content addressing.** The name *is* the content. Same audio → same name → stored once; the URL never changes meaning, so it can be cached forever; and the name can only be 64 hex digits, so `../../secrets` can never be a file name.

## 2. The architecture

```mermaid
flowchart LR
    H["Handlers / jobs<br/>(Tasks 3-5)"] --> I["ILessonRepository"]
    I --> S["SqliteLessonRepository<br/>SQLiteCpp, one connection + mutex"]
    S --> DB[("podclass.db<br/>lessons, segments<br/>user_version = 1")]
    H --> A["AudioStore"]
    A --> F[("audio/ab/ab12...ef.wav")]
    S -. "segments.audio_hash" .-> F
    A --> SH["Sha256"]
```

```mermaid
stateDiagram-v2
    [*] --> generating: create()
    generating --> completed: finish()
    generating --> failed: finish(error) / fail_interrupted()
    generating --> cancelled: finish()
    completed --> [*]
    failed --> [*]
    cancelled --> [*]
```

A lesson leaves "generating" exactly once. Trying to finish it again returns `Conflict`.

## 3. The workflow

1. **Start:** `open()` creates or opens the file, turns on foreign keys, WAL mode (readers don't block the writer) and a 5-second busy timeout. It reads `PRAGMA user_version` and applies each missing migration inside a transaction.
2. **Create:** a request makes a row with status `generating`.
3. **Progress:** each finished segment is inserted (`add_segment`). The audio bytes go to `AudioStore::put`, and the returned hash is stored in the segment row.
4. **Finish:** `finish(Completed | Failed(error) | Cancelled)`.
5. **After a crash:** on the next start `fail_interrupted()` marks lessons still "generating" as failed, so the app never shows a spinner that will never stop.

## 4. The technology

| Piece | Role | Interview one-liner |
| :--- | :--- | :--- |
| **SQLite** | Embedded database: one file, no server | Ideal for a single-node app; ACID transactions; public domain |
| **SQLiteCpp 3.3.3** | RAII C++ wrapper | Statements/transactions clean up automatically; errors become exceptions that we convert to `Result` |
| **`PRAGMA user_version`** | Schema version stored in the file | Simple, built-in migration counter |
| **Bound parameters** (`?`) | Pass values | The only defence that always works against SQL injection |
| **WAL mode** | Write-ahead log | Reads proceed while a write happens |
| **Foreign key + `ON DELETE CASCADE`** | Integrity | Deleting a lesson removes its segments |
| **SHA-256** | Content hash | 256-bit digest; collisions are not a practical concern; we implemented it ourselves and check NIST vectors |
| **Atomic rename** | Safe file writes | Write to a temp name, then rename; readers never see half a file |

## 5. Folder and files

```text
backend/src/storage/lesson_repository.hpp         # ILessonRepository, records, LessonStatus
backend/src/storage/sqlite_lesson_repository.{hpp,cpp}
backend/src/storage/audio_store.{hpp,cpp}
backend/src/util/sha256.{hpp,cpp}
backend/src/util/ids.{hpp,cpp}                    # lsn_ + 16 hex, is_lesson_id
backend/tests/unit/{sha256,ids,audio_store,sqlite_lesson_repository}_test.cpp
backend/vcpkg.json                                 # + sqlitecpp
```

## 6. Complete code

All files are at the paths above.

## 7. The important code explained

**a) A migration list that only grows**

```cpp
constexpr std::array<const char*, 1> kMigrations = { /* v1 SQL */ };
for (int v = current; v < latest; ++v) {
    SQLite::Transaction t(*db);
    db->exec(kMigrations[v]);
    db->exec("PRAGMA user_version = " + std::to_string(v + 1));
    t.commit();
}
```

Migration `i` upgrades version `i` to `i+1`. Never edit one that has shipped: append a new one. The transaction means a failed migration leaves the file at the old version.

**b) Refuse the future**

```cpp
if (current > latest_schema_version()) return Error{InvalidArgument, "created by a newer PodClass ..."};
```

An old program must never write into a layout it doesn't understand. Test: set `user_version = 999`, expect refusal.

**c) Finish exactly once, in one SQL statement**

```sql
UPDATE lessons SET status = ?, ... WHERE id = ? AND status = 'generating'
```

If 0 rows change, someone already finished it → `Conflict`. The check and the write are one atomic step, so a "cancel" racing a "completed" cannot overwrite it.

**d) Parameters, never string-building.** Every user-supplied value goes through `q.bind(n, value)`. Test: a title `x'); DROP TABLE lessons;--` is stored and read back as plain text, and the table still exists.

**e) Path-safe audio names**

```cpp
bool is_valid_hash(std::string_view h) { /* exactly 64 chars of [0-9a-f] */ }
```

`path_for` rejects anything else before building a path. A request for `/audio/../../etc/passwd` never reaches the file system.

**f) Dedupe and atomic write**

```cpp
if (is_regular_file(target) && file_size(target) == bytes.size()) return info; // already stored
// else: write "<hash>.wav.tmpXXXXXXXX", then rename onto the final name
```

The temp name has random characters, so two threads storing the same audio don't clobber each other's temp file.

**g) A bug caught at compile time.** `q.bind(4, static_cast<long long>(now))` was *ambiguous*: SQLiteCpp overloads `int32_t`, `uint32_t` and `int64_t`, and on Linux `int64_t` is `long`, not `long long`. Casting to `std::int64_t` picks the right one on every platform.

**h) One connection, one mutex.** SQLite connections are not meant to be shared between threads without care. A `std::mutex` serialises calls. It is simple and fast enough for our write rate; a connection pool is a PostgreSQL-era concern.

## 8. Run it

```powershell
cd backend
cmake --preset dev            # vcpkg installs sqlitecpp (and sqlite3) the first time
cmake --build --preset dev
ctest --preset dev            # 193 tests
.\build\dev\podclass_unit_tests.exe --gtest_filter="SqliteRepo.*:AudioStore.*:Sha256.*"
```

No server is needed. Tests use `:memory:` databases and temporary folders.

## 9. Expected output

```text
[ RUN      ] SqliteRepo.DataSurvivesClosingAndReopeningTheFile
[       OK ] SqliteRepo.DataSurvivesClosingAndReopeningTheFile
...
100% tests passed, 0 tests failed out of 193
```

**What was actually run (Linux sandbox):** 193/193 (175 unit + 18 integration), ASan/UBSan and ThreadSanitizer clean. SQLiteCpp 3.3.3 was built from its git tag against the system SQLite 3.45.1. **The Windows/vcpkg combination is verified only by CI** (see the commit's run).

## 10. Common problems

| Message | Fix |
| :--- | :--- |
| `Could not find SQLiteCppConfig.cmake` | Old build folder: delete `build\dev`, reconfigure (vcpkg adds the port) |
| `database is locked` | Another program has the file open for writing; the 5 s busy timeout expired |
| `created by a newer PodClass` | You opened a database written by a later version; use a matching build or another file |
| `file is not a database` | The path points at some other file; delete it or choose another |
| Stray `podclass.db-wal` / `-shm` files | Normal in WAL mode; they merge into the main file when the last connection closes |

## 11. Test the feature

| Test | Proves |
| :--- | :--- |
| `Sha256.NistVectors`, `MillionAs`, `IncrementalEqualsOneShot...` | Correct hash for every chunk boundary (55, 56, 63, 64, 65 bytes) |
| `Ids.*` | Unique, well-formed ids; the validator rejects traversal and SQL text |
| `AudioStore.*` (6) | Hash naming, dedupe with no leftover temp file, bad extensions, traversal refusal |
| `SqliteRepo.CreateGetRoundTrip...` | Devanagari text, segment ordering, timestamps |
| `SqliteRepo.FinishHappensExactlyOnce` | Final states are final |
| `SqliteRepo.ListIsNewestFirst...` | Paging and counts |
| `SqliteRepo.RemoveDeletesItsSegmentsToo` | Cascade |
| `SqliteRepo.SqlInjectionStringsAreJustData` | Parameters |
| `SqliteRepo.FailInterrupted...` | Crash recovery |
| `SqliteRepo.DataSurvives...`, `RefusesADatabaseFromANewerVersion`, `ANonDatabaseFile...` | Real file behaviour |

## 12. How it connects to the next module

**Task 3** adds the **job scheduler** and `POST /api/v1/lessons`. The handler validates the request, calls `create()` (status `generating`), returns **202 Accepted** with the lesson id, and a worker runs the Phase 2 pipeline: each voiced segment goes to `AudioStore::put`, then `add_segment`; at the end `finish()`. Cancelling stops the job's `stop_token`. On server start, `fail_interrupted()` runs once.

## 13. GitHub workflow

Commit: `feat(phase-3): SQLite lesson repository with migrations, content-hashed audio store`, pushed to `main`.

---

### Interview questions

1. *Why the repository pattern?* → Callers depend on an interface; swapping SQLite for PostgreSQL, or a fake for tests, changes no caller.
2. *How do you migrate a schema safely?* → Version number in the file; ordered, append-only migrations, each in a transaction; refuse files from a newer version.
3. *How do you prevent SQL injection?* → Never concatenate input into SQL; bind parameters. Also validate ids before they get near the database.
4. *Why name audio files by their hash?* → Deduplication, immutable cacheable URLs, and no user-controlled characters in file names.
5. *What does the "UPDATE ... WHERE status = 'generating'" buy you?* → An atomic compare-and-set: two racing finishers cannot both win.
6. *Why write to a temp file then rename?* → Rename is atomic on the same volume, so a reader sees either no file or the whole file.
7. *Why WAL mode?* → Readers don't block the writer and vice versa; good for a server that streams while it writes.
