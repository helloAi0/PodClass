#include "storage/sqlite_lesson_repository.hpp"

#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>

namespace podclass::storage {
namespace {

// Migrations: index i upgrades the database from version i to version i+1.
// NEVER edit a migration that has shipped; append a new one.
constexpr std::array<const char*, 5> kMigrations = {
    // v1: lessons and their segments
    R"SQL(
    CREATE TABLE lessons (
        id            TEXT PRIMARY KEY,
        status        TEXT NOT NULL CHECK (status IN ('generating','completed','failed','cancelled')),
        title         TEXT NOT NULL DEFAULT '',
        language      TEXT NOT NULL,
        level         TEXT NOT NULL,
        error_code    TEXT NOT NULL DEFAULT '',
        error_message TEXT NOT NULL DEFAULT '',
        created_at    INTEGER NOT NULL,
        updated_at    INTEGER NOT NULL
    );
    CREATE INDEX idx_lessons_created ON lessons (created_at DESC);
    CREATE TABLE segments (
        lesson_id    TEXT NOT NULL REFERENCES lessons (id) ON DELETE CASCADE,
        idx          INTEGER NOT NULL CHECK (idx >= 0),
        kind         TEXT NOT NULL,
        display_text TEXT NOT NULL,
        spoken_text  TEXT NOT NULL,
        audio_hash   TEXT NOT NULL DEFAULT '',
        duration_ms  INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (lesson_id, idx)
    );
    )SQL",
    // v2: tutor sessions (one row per lesson) and question/answer turns
    R"SQL(
    CREATE TABLE tutor_sessions (
        lesson_id           TEXT PRIMARY KEY REFERENCES lessons (id) ON DELETE CASCADE,
        state               TEXT NOT NULL,
        segments_ready      INTEGER NOT NULL,
        generation_finished INTEGER NOT NULL,
        generation_failed   INTEGER NOT NULL,
        current_segment     INTEGER NOT NULL,
        resume_segment      INTEGER,
        resume_offset_ms    INTEGER,
        after_lesson        INTEGER NOT NULL,
        answer_jobs_started INTEGER NOT NULL,
        active_answer_job   INTEGER NOT NULL,
        updated_at          INTEGER NOT NULL
    );
    CREATE INDEX idx_tutor_sessions_state ON tutor_sessions (state);
    CREATE TABLE tutor_turns (
        lesson_id       TEXT NOT NULL REFERENCES lessons (id) ON DELETE CASCADE,
        job_id          INTEGER NOT NULL,
        question        TEXT NOT NULL,
        style           TEXT NOT NULL,
        about_segment   INTEGER NOT NULL,
        about_offset_ms INTEGER NOT NULL,
        status          TEXT NOT NULL CHECK (status IN ('pending','ready','failed','cancelled')),
        answer_display  TEXT NOT NULL DEFAULT '',
        answer_spoken   TEXT NOT NULL DEFAULT '',
        audio_hash      TEXT NOT NULL DEFAULT '',
        duration_ms     INTEGER NOT NULL DEFAULT 0,
        error_message   TEXT NOT NULL DEFAULT '',
        created_at      INTEGER NOT NULL,
        PRIMARY KEY (lesson_id, job_id)
    );
    )SQL",
    // v3: the voice persona chosen for the lesson (empty = the language's default, kept for old rows)
    R"SQL(
    ALTER TABLE lessons ADD COLUMN voice TEXT NOT NULL DEFAULT '';
    )SQL",
    // v4: podcast episodes, their hosts' voices and the script (one row per turn)
    R"SQL(
    CREATE TABLE podcasts (
        id             TEXT PRIMARY KEY,
        status         TEXT NOT NULL CHECK (status IN ('generating','ready','failed','cancelled')),
        title          TEXT NOT NULL DEFAULT '',
        language       TEXT NOT NULL,
        host_count     INTEGER NOT NULL CHECK (host_count IN (2,3)),
        target_minutes INTEGER NOT NULL,
        presenter_voice TEXT NOT NULL,
        expert_voice    TEXT NOT NULL,
        student_voice   TEXT NOT NULL DEFAULT '',
        error_code     TEXT NOT NULL DEFAULT '',
        error_message  TEXT NOT NULL DEFAULT '',
        created_at     INTEGER NOT NULL,
        updated_at     INTEGER NOT NULL
    );
    CREATE INDEX idx_podcasts_created ON podcasts (created_at DESC);
    CREATE TABLE podcast_turns (
        podcast_id TEXT NOT NULL REFERENCES podcasts (id) ON DELETE CASCADE,
        idx        INTEGER NOT NULL CHECK (idx >= 0),
        speaker    TEXT NOT NULL CHECK (speaker IN ('presenter','expert','student')),
        text       TEXT NOT NULL,
        PRIMARY KEY (podcast_id, idx)
    );
    )SQL",
    // v5: voiced turns and the finished episode
    R"SQL(
    ALTER TABLE podcast_turns ADD COLUMN audio_hash TEXT NOT NULL DEFAULT '';
    ALTER TABLE podcast_turns ADD COLUMN duration_ms INTEGER NOT NULL DEFAULT 0;
    ALTER TABLE podcasts ADD COLUMN render_status TEXT NOT NULL DEFAULT 'none';
    ALTER TABLE podcasts ADD COLUMN episode_hash TEXT NOT NULL DEFAULT '';
    ALTER TABLE podcasts ADD COLUMN episode_ms INTEGER NOT NULL DEFAULT 0;
    ALTER TABLE podcasts ADD COLUMN render_error_code TEXT NOT NULL DEFAULT '';
    ALTER TABLE podcasts ADD COLUMN render_error_message TEXT NOT NULL DEFAULT '';
    )SQL"
};

Error db_error(const std::exception& e) {
    // The message names the SQLite problem ("database is locked"); it never
    // contains user text because every value is bound as a parameter.
    return Error{ErrorCode::Internal, std::string("database error: ") + e.what()};
}

}  // namespace

std::string_view to_string(LessonStatus status) noexcept {
    switch (status) {
        case LessonStatus::Generating:
            return "generating";
        case LessonStatus::Completed:
            return "completed";
        case LessonStatus::Failed:
            return "failed";
        case LessonStatus::Cancelled:
            return "cancelled";
    }
    return "generating";
}

std::optional<LessonStatus> lesson_status_from_string(std::string_view text) noexcept {
    for (const auto s : {LessonStatus::Generating, LessonStatus::Completed, LessonStatus::Failed,
                         LessonStatus::Cancelled}) {
        if (to_string(s) == text) {
            return s;
        }
    }
    return std::nullopt;
}

struct SqliteLessonRepository::Impl {
    std::unique_ptr<SQLite::Database> db;
    std::function<std::int64_t()> now;
    std::mutex mutex;  // one connection, one user at a time

    bool lesson_exists(const std::string& id) {
        SQLite::Statement q(*db, "SELECT 1 FROM lessons WHERE id = ?");
        q.bind(1, id);
        return q.executeStep();
    }
};

SqliteLessonRepository::SqliteLessonRepository(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}
SqliteLessonRepository::~SqliteLessonRepository() = default;

int SqliteLessonRepository::latest_schema_version() noexcept {
    return static_cast<int>(kMigrations.size());
}

Result<std::unique_ptr<SqliteLessonRepository>> SqliteLessonRepository::open(
    SqliteOptions options) {
    try {
        auto impl = std::make_unique<Impl>();
        impl->now = options.now ? std::move(options.now) : [] {
            return static_cast<std::int64_t>(
                std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count());
        };
        impl->db = std::make_unique<SQLite::Database>(
            options.path.string(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE, 5000 /*busy ms*/);
        impl->db->exec("PRAGMA foreign_keys = ON");
        if (options.path != ":memory:") {
            impl->db->exec("PRAGMA journal_mode = WAL");  // readers do not block the writer
            impl->db->exec("PRAGMA synchronous = NORMAL");
        }

        const int current = impl->db->execAndGet("PRAGMA user_version").getInt();
        if (current > latest_schema_version()) {
            return Error{ErrorCode::InvalidArgument,
                         "this database was created by a newer PodClass (schema " +
                             std::to_string(current) + "); update PodClass or use another file"};
        }
        for (int v = current; v < latest_schema_version(); ++v) {
            SQLite::Transaction transaction(*impl->db);  // all-or-nothing per migration
            impl->db->exec(kMigrations[static_cast<std::size_t>(v)]);
            impl->db->exec("PRAGMA user_version = " + std::to_string(v + 1));
            transaction.commit();
        }
        return std::unique_ptr<SqliteLessonRepository>(new SqliteLessonRepository(std::move(impl)));
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

int SqliteLessonRepository::schema_version() {
    const std::lock_guard lock(impl_->mutex);
    return impl_->db->execAndGet("PRAGMA user_version").getInt();
}

Result<void> SqliteLessonRepository::create(const NewLesson& lesson) {
    if (lesson.id.empty()) {
        return Error{ErrorCode::InvalidArgument, "lesson id is empty"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        if (impl_->lesson_exists(lesson.id)) {
            return Error{ErrorCode::Conflict, "a lesson with this id already exists"};
        }
        const auto now = impl_->now();
        SQLite::Statement q(
            *impl_->db,
            "INSERT INTO lessons (id, status, language, level, voice, created_at, updated_at) "
            "VALUES (?, 'generating', ?, ?, ?, ?, ?)");
        q.bind(1, lesson.id);
        q.bind(2, lesson.language);
        q.bind(3, lesson.level);
        q.bind(4, lesson.voice);
        q.bind(5, static_cast<std::int64_t>(now));
        q.bind(6, static_cast<std::int64_t>(now));
        q.exec();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::set_title(const std::string& id, const std::string& title) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE lessons SET title = ?, updated_at = ? WHERE id = ?");
        q.bind(1, title);
        q.bind(2, static_cast<std::int64_t>(impl_->now()));
        q.bind(3, id);
        if (q.exec() == 0) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::add_segment(const std::string& id, const StoredSegment& s) {
    if (s.index < 0) {
        return Error{ErrorCode::InvalidArgument, "segment index must be >= 0"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        if (!impl_->lesson_exists(id)) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        SQLite::Statement dup(*impl_->db, "SELECT 1 FROM segments WHERE lesson_id = ? AND idx = ?");
        dup.bind(1, id);
        dup.bind(2, s.index);
        if (dup.executeStep()) {
            return Error{ErrorCode::Conflict, "this segment is already stored"};
        }
        SQLite::Transaction transaction(*impl_->db);
        SQLite::Statement q(
            *impl_->db,
            "INSERT INTO segments (lesson_id, idx, kind, display_text, spoken_text, "
            "audio_hash, duration_ms) VALUES (?, ?, ?, ?, ?, ?, ?)");
        q.bind(1, id);
        q.bind(2, s.index);
        q.bind(3, std::string(to_string(s.kind)));
        q.bind(4, s.display_text);
        q.bind(5, s.spoken_text);
        q.bind(6, s.audio_hash);
        q.bind(7, s.duration_ms);
        q.exec();
        SQLite::Statement touch(*impl_->db, "UPDATE lessons SET updated_at = ? WHERE id = ?");
        touch.bind(1, static_cast<std::int64_t>(impl_->now()));
        touch.bind(2, id);
        touch.exec();
        transaction.commit();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::finish(const std::string& id, LessonStatus status,
                                            const std::optional<Error>& error) {
    if (status == LessonStatus::Generating) {
        return Error{ErrorCode::InvalidArgument, "finish() needs a final status"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        if (!impl_->lesson_exists(id)) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        SQLite::Statement q(*impl_->db,
                            "UPDATE lessons SET status = ?, error_code = ?, error_message = ?, "
                            "updated_at = ? WHERE id = ? AND status = 'generating'");
        q.bind(1, std::string(to_string(status)));
        q.bind(2, error ? std::string(podclass::to_string(error->code)) : std::string());
        q.bind(3, error ? error->message : std::string());
        q.bind(4, static_cast<std::int64_t>(impl_->now()));
        q.bind(5, id);
        if (q.exec() == 0) {
            return Error{ErrorCode::Conflict, "the lesson has already finished"};
        }
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<LessonRecord> SqliteLessonRepository::get(const std::string& id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT status, title, language, level, error_code, error_message, "
                            "created_at, updated_at, voice FROM lessons WHERE id = ?");
        q.bind(1, id);
        if (!q.executeStep()) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        LessonRecord r;
        r.id = id;
        r.status =
            lesson_status_from_string(q.getColumn(0).getString()).value_or(LessonStatus::Failed);
        r.title = q.getColumn(1).getString();
        r.language = q.getColumn(2).getString();
        r.level = q.getColumn(3).getString();
        r.error_code = q.getColumn(4).getString();
        r.error_message = q.getColumn(5).getString();
        r.voice = q.getColumn(8).getString();
        r.created_at = q.getColumn(6).getInt64();
        r.updated_at = q.getColumn(7).getInt64();

        SQLite::Statement segs(
            *impl_->db,
            "SELECT idx, kind, display_text, spoken_text, audio_hash, duration_ms "
            "FROM segments WHERE lesson_id = ? ORDER BY idx");
        segs.bind(1, id);
        while (segs.executeStep()) {
            StoredSegment s;
            s.index = segs.getColumn(0).getInt();
            s.kind = segment_kind_from_string(segs.getColumn(1).getString())
                         .value_or(SegmentKind::Introduction);
            s.display_text = segs.getColumn(2).getString();
            s.spoken_text = segs.getColumn(3).getString();
            s.audio_hash = segs.getColumn(4).getString();
            s.duration_ms = segs.getColumn(5).getInt();
            r.segments.push_back(std::move(s));
        }
        return r;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<std::vector<LessonSummary>> SqliteLessonRepository::list(int limit, int offset) {
    if (limit < 1 || limit > 200 || offset < 0) {
        return Error{ErrorCode::InvalidArgument, "limit must be 1..200 and offset >= 0"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(
            *impl_->db,
            "SELECT l.id, l.status, l.title, l.language, l.level, l.created_at, "
            "(SELECT COUNT(*) FROM segments s WHERE s.lesson_id = l.id) "
            "FROM lessons l ORDER BY l.created_at DESC, l.id DESC LIMIT ? OFFSET ?");
        q.bind(1, limit);
        q.bind(2, offset);
        std::vector<LessonSummary> out;
        while (q.executeStep()) {
            LessonSummary s;
            s.id = q.getColumn(0).getString();
            s.status = lesson_status_from_string(q.getColumn(1).getString())
                           .value_or(LessonStatus::Failed);
            s.title = q.getColumn(2).getString();
            s.language = q.getColumn(3).getString();
            s.level = q.getColumn(4).getString();
            s.created_at = q.getColumn(5).getInt64();
            s.segment_count = q.getColumn(6).getInt();
            out.push_back(std::move(s));
        }
        return out;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::remove(const std::string& id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db, "DELETE FROM lessons WHERE id = ?");  // segments cascade
        q.bind(1, id);
        if (q.exec() == 0) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<int> SqliteLessonRepository::fail_interrupted() {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE lessons SET status = 'failed', error_code = 'cancelled', "
                            "error_message = 'the server stopped before this lesson finished', "
                            "updated_at = ? WHERE status = 'generating'");
        q.bind(1, static_cast<std::int64_t>(impl_->now()));
        return q.exec();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

}  // namespace podclass::storage

// ===== ITutorRepository ======================================================

namespace podclass::storage {

std::string_view to_string(TurnStatus status) noexcept {
    switch (status) {
        case TurnStatus::Pending:
            return "pending";
        case TurnStatus::Ready:
            return "ready";
        case TurnStatus::Failed:
            return "failed";
        case TurnStatus::Cancelled:
            return "cancelled";
    }
    return "pending";
}

namespace {

TurnStatus turn_status_from_string(std::string_view text) {
    for (const auto s : {TurnStatus::Pending, TurnStatus::Ready, TurnStatus::Failed, TurnStatus::Cancelled}) {
        if (to_string(s) == text) {
            return s;
        }
    }
    return TurnStatus::Failed;
}

}  // namespace

Result<std::optional<TutorSession>> SqliteLessonRepository::load_session(const std::string& lesson_id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT state, segments_ready, generation_finished, generation_failed, "
                            "current_segment, resume_segment, resume_offset_ms, after_lesson, "
                            "answer_jobs_started, active_answer_job FROM tutor_sessions WHERE lesson_id = ?");
        q.bind(1, lesson_id);
        if (!q.executeStep()) {
            return std::optional<TutorSession>{};
        }
        const auto state = tutor_state_from_string(q.getColumn(0).getString());
        if (!state) {
            return Error{ErrorCode::Internal, "stored tutor session has an unknown state"};
        }
        TutorSession s;
        s.state = *state;
        s.segments_ready = q.getColumn(1).getInt();
        s.generation_finished = q.getColumn(2).getInt() != 0;
        s.generation_failed = q.getColumn(3).getInt() != 0;
        s.current_segment = q.getColumn(4).getInt();
        if (!q.getColumn(5).isNull()) {
            s.resume_point = Position{q.getColumn(5).getInt(), q.getColumn(6).getInt()};
        }
        s.after_lesson = q.getColumn(7).getInt() != 0;
        s.answer_jobs_started = static_cast<std::uint64_t>(q.getColumn(8).getInt64());
        s.active_answer_job = static_cast<std::uint64_t>(q.getColumn(9).getInt64());
        if (!is_consistent(s)) {
            return Error{ErrorCode::Internal, "stored tutor session is inconsistent"};
        }
        return std::optional<TutorSession>{s};
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::save_session(const std::string& lesson_id, const TutorSession& s) {
    if (!is_consistent(s)) {
        return Error{ErrorCode::InvalidArgument, "refusing to store an inconsistent tutor session"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        if (!impl_->lesson_exists(lesson_id)) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        SQLite::Statement q(*impl_->db,
                            "INSERT OR REPLACE INTO tutor_sessions (lesson_id, state, segments_ready, "
                            "generation_finished, generation_failed, current_segment, resume_segment, "
                            "resume_offset_ms, after_lesson, answer_jobs_started, active_answer_job, updated_at) "
                            "VALUES (?,?,?,?,?,?,?,?,?,?,?,?)");
        q.bind(1, lesson_id);
        q.bind(2, std::string(to_string(s.state)));
        q.bind(3, s.segments_ready);
        q.bind(4, s.generation_finished ? 1 : 0);
        q.bind(5, s.generation_failed ? 1 : 0);
        q.bind(6, s.current_segment);
        if (s.resume_point) {
            q.bind(7, s.resume_point->segment_index);
            q.bind(8, s.resume_point->offset_ms);
        } else {
            q.bind(7);  // NULL
            q.bind(8);
        }
        q.bind(9, s.after_lesson ? 1 : 0);
        q.bind(10, static_cast<std::int64_t>(s.answer_jobs_started));
        q.bind(11, static_cast<std::int64_t>(s.active_answer_job));
        q.bind(12, static_cast<std::int64_t>(impl_->now()));
        q.exec();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<std::vector<std::string>> SqliteLessonRepository::lessons_in_state(TutorState state) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db, "SELECT lesson_id FROM tutor_sessions WHERE state = ? ORDER BY lesson_id");
        q.bind(1, std::string(to_string(state)));
        std::vector<std::string> ids;
        while (q.executeStep()) {
            ids.push_back(q.getColumn(0).getString());
        }
        return ids;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::add_turn(const std::string& lesson_id, const StoredTurn& t) {
    const std::lock_guard lock(impl_->mutex);
    try {
        if (!impl_->lesson_exists(lesson_id)) {
            return Error{ErrorCode::NotFound, "no such lesson"};
        }
        SQLite::Statement exists(*impl_->db, "SELECT 1 FROM tutor_turns WHERE lesson_id = ? AND job_id = ?");
        exists.bind(1, lesson_id);
        exists.bind(2, static_cast<std::int64_t>(t.job_id));
        if (exists.executeStep()) {
            return Error{ErrorCode::Conflict, "that answer job already has a turn"};
        }
        SQLite::Statement q(*impl_->db,
                            "INSERT INTO tutor_turns (lesson_id, job_id, question, style, about_segment, "
                            "about_offset_ms, status, created_at) VALUES (?,?,?,?,?,?,?,?)");
        q.bind(1, lesson_id);
        q.bind(2, static_cast<std::int64_t>(t.job_id));
        q.bind(3, t.question);
        q.bind(4, t.style);
        q.bind(5, t.about_segment);
        q.bind(6, t.about_offset_ms);
        q.bind(7, std::string(to_string(TurnStatus::Pending)));
        q.bind(8, static_cast<std::int64_t>(impl_->now()));
        q.exec();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::finish_turn(const std::string& lesson_id, std::uint64_t job_id,
                                                 const TurnOutcome& o) {
    if (o.status == TurnStatus::Pending) {
        return Error{ErrorCode::InvalidArgument, "a turn cannot be finished as pending"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE tutor_turns SET status = ?, answer_display = ?, answer_spoken = ?, "
                            "audio_hash = ?, duration_ms = ?, error_message = ? "
                            "WHERE lesson_id = ? AND job_id = ? AND status = 'pending'");
        q.bind(1, std::string(to_string(o.status)));
        q.bind(2, o.answer_display);
        q.bind(3, o.answer_spoken);
        q.bind(4, o.audio_hash);
        q.bind(5, o.duration_ms);
        q.bind(6, o.error_message);
        q.bind(7, lesson_id);
        q.bind(8, static_cast<std::int64_t>(job_id));
        if (q.exec() == 1) {
            return ok();
        }
        SQLite::Statement exists(*impl_->db, "SELECT 1 FROM tutor_turns WHERE lesson_id = ? AND job_id = ?");
        exists.bind(1, lesson_id);
        exists.bind(2, static_cast<std::int64_t>(job_id));
        if (exists.executeStep()) {
            return Error{ErrorCode::Conflict, "the turn has already finished"};
        }
        return Error{ErrorCode::NotFound, "no such turn"};
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<std::vector<StoredTurn>> SqliteLessonRepository::turns(const std::string& lesson_id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT job_id, question, style, about_segment, about_offset_ms, status, "
                            "answer_display, answer_spoken, audio_hash, duration_ms, error_message, created_at "
                            "FROM tutor_turns WHERE lesson_id = ? ORDER BY job_id");
        q.bind(1, lesson_id);
        std::vector<StoredTurn> out;
        while (q.executeStep()) {
            StoredTurn t;
            t.job_id = static_cast<std::uint64_t>(q.getColumn(0).getInt64());
            t.question = q.getColumn(1).getString();
            t.style = q.getColumn(2).getString();
            t.about_segment = q.getColumn(3).getInt();
            t.about_offset_ms = q.getColumn(4).getInt();
            t.status = turn_status_from_string(q.getColumn(5).getString());
            t.answer_display = q.getColumn(6).getString();
            t.answer_spoken = q.getColumn(7).getString();
            t.audio_hash = q.getColumn(8).getString();
            t.duration_ms = q.getColumn(9).getInt();
            t.error_message = q.getColumn(10).getString();
            t.created_at = q.getColumn(11).getInt64();
            out.push_back(std::move(t));
        }
        return out;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<int> SqliteLessonRepository::fail_pending_turns() {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE tutor_turns SET status = 'failed', error_message = 'interrupted' "
                            "WHERE status = 'pending'");
        return q.exec();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

// ---------------------------------------------------------------- podcasts

std::string_view to_string(PodcastStatus status) noexcept {
    switch (status) {
        case PodcastStatus::Generating: return "generating";
        case PodcastStatus::Ready: return "ready";
        case PodcastStatus::Failed: return "failed";
        case PodcastStatus::Cancelled: return "cancelled";
    }
    return "generating";
}

std::string_view to_string(RenderStatus status) noexcept {
    switch (status) {
        case RenderStatus::None: return "none";
        case RenderStatus::Rendering: return "rendering";
        case RenderStatus::Done: return "done";
        case RenderStatus::Failed: return "failed";
        case RenderStatus::Cancelled: return "cancelled";
    }
    return "none";
}

namespace {

RenderStatus render_status_from(std::string_view text) {
    for (const auto s : {RenderStatus::None, RenderStatus::Rendering, RenderStatus::Done, RenderStatus::Failed, RenderStatus::Cancelled}) {
        if (to_string(s) == text) return s;
    }
    return RenderStatus::Failed;
}

bool is_rendering(SQLite::Database& db, const std::string& id) {
    SQLite::Statement q(db, "SELECT render_status FROM podcasts WHERE id = ?");
    q.bind(1, id);
    return q.executeStep() && q.getColumn(0).getString() == "rendering";
}

PodcastStatus podcast_status_from(std::string_view text) {
    for (const auto s : {PodcastStatus::Generating, PodcastStatus::Ready, PodcastStatus::Failed, PodcastStatus::Cancelled}) {
        if (to_string(s) == text) return s;
    }
    return PodcastStatus::Failed;
}

// Returns the status, or NotFound.
Result<PodcastStatus> podcast_status(SQLite::Database& db, const std::string& id) {
    SQLite::Statement q(db, "SELECT status FROM podcasts WHERE id = ?");
    q.bind(1, id);
    if (!q.executeStep()) return Error{ErrorCode::NotFound, "no such podcast"};
    return podcast_status_from(q.getColumn(0).getString());
}

void write_turns(SQLite::Database& db, const std::string& id, const PodcastScript& script) {
    SQLite::Statement del(db, "DELETE FROM podcast_turns WHERE podcast_id = ?");
    del.bind(1, id);
    del.exec();
    int index = 0;
    for (const auto& turn : script.turns) {
        SQLite::Statement ins(db, "INSERT INTO podcast_turns (podcast_id, idx, speaker, text) VALUES (?, ?, ?, ?)");
        ins.bind(1, id);
        ins.bind(2, index++);
        ins.bind(3, std::string(to_id(turn.speaker)));
        ins.bind(4, turn.text);
        ins.exec();
    }
}

}  // namespace

Result<void> SqliteLessonRepository::create_podcast(const NewPodcast& podcast) {
    if (podcast.id.empty()) return Error{ErrorCode::InvalidArgument, "podcast id is empty"};
    const std::lock_guard lock(impl_->mutex);
    try {
        if (podcast_status(*impl_->db, podcast.id)) return Error{ErrorCode::Conflict, "a podcast with this id already exists"};
        const auto now = impl_->now();
        SQLite::Statement q(*impl_->db,
                            "INSERT INTO podcasts (id, status, language, host_count, target_minutes, presenter_voice, "
                            "expert_voice, student_voice, created_at, updated_at) VALUES (?, 'generating', ?, ?, ?, ?, ?, ?, ?, ?)");
        q.bind(1, podcast.id);
        q.bind(2, podcast.language);
        q.bind(3, podcast.host_count);
        q.bind(4, podcast.target_minutes);
        q.bind(5, podcast.voices.presenter);
        q.bind(6, podcast.voices.expert);
        q.bind(7, podcast.voices.student);
        q.bind(8, static_cast<std::int64_t>(now));
        q.bind(9, static_cast<std::int64_t>(now));
        q.exec();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::save_generated(const std::string& id, const PodcastScript& script) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Transaction transaction(*impl_->db);
        auto status = podcast_status(*impl_->db, id);
        if (!status) return status.error();
        if (*status != PodcastStatus::Generating) return Error{ErrorCode::Conflict, "the podcast has already finished"};
        write_turns(*impl_->db, id, script);
        SQLite::Statement q(*impl_->db, "UPDATE podcasts SET status = 'ready', title = ?, updated_at = ? WHERE id = ?");
        q.bind(1, script.title);
        q.bind(2, static_cast<std::int64_t>(impl_->now()));
        q.bind(3, id);
        q.exec();
        transaction.commit();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::replace_script(const std::string& id, const PodcastScript& script) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Transaction transaction(*impl_->db);
        auto status = podcast_status(*impl_->db, id);
        if (!status) return status.error();
        if (*status != PodcastStatus::Ready) return Error{ErrorCode::Conflict, "only a finished script can be edited"};
        if (is_rendering(*impl_->db, id)) return Error{ErrorCode::Conflict, "the episode is being voiced; wait or cancel first"};

        // Turns that did not change keep their voiced file, so only edited turns need voicing again.
        struct Old {
            std::string speaker, text, hash;
            int ms;
            bool used;
        };
        std::vector<Old> old;
        {
            SQLite::Statement q(*impl_->db, "SELECT speaker, text, audio_hash, duration_ms FROM podcast_turns WHERE podcast_id = ? ORDER BY idx");
            q.bind(1, id);
            while (q.executeStep()) old.push_back({q.getColumn(0).getString(), q.getColumn(1).getString(), q.getColumn(2).getString(), q.getColumn(3).getInt(), false});
        }
        write_turns(*impl_->db, id, script);
        int index = 0;
        for (const auto& turn : script.turns) {
            const std::string speaker(to_id(turn.speaker));
            for (auto& o : old) {
                if (!o.used && !o.hash.empty() && o.speaker == speaker && o.text == turn.text) {
                    o.used = true;
                    SQLite::Statement u(*impl_->db, "UPDATE podcast_turns SET audio_hash = ?, duration_ms = ? WHERE podcast_id = ? AND idx = ?");
                    u.bind(1, o.hash);
                    u.bind(2, o.ms);
                    u.bind(3, id);
                    u.bind(4, index);
                    u.exec();
                    break;
                }
            }
            ++index;
        }
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET title = ?, render_status = 'none', episode_hash = '', episode_ms = 0, "
                            "render_error_code = '', render_error_message = '', updated_at = ? WHERE id = ?");
        q.bind(1, script.title);
        q.bind(2, static_cast<std::int64_t>(impl_->now()));
        q.bind(3, id);
        q.exec();
        transaction.commit();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::set_voices(const std::string& id, const HostVoices& voices) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Transaction transaction(*impl_->db);
        auto status = podcast_status(*impl_->db, id);
        if (!status) return status.error();
        if (*status != PodcastStatus::Ready) return Error{ErrorCode::Conflict, "voices can be changed once the script is ready"};
        if (is_rendering(*impl_->db, id)) return Error{ErrorCode::Conflict, "the episode is being voiced; wait or cancel first"};
        bool changed = false;
        {
            SQLite::Statement q(*impl_->db, "SELECT presenter_voice, expert_voice, student_voice FROM podcasts WHERE id = ?");
            q.bind(1, id);
            if (q.executeStep()) {
                changed = q.getColumn(0).getString() != voices.presenter || q.getColumn(1).getString() != voices.expert ||
                          q.getColumn(2).getString() != voices.student;
            }
        }
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET presenter_voice = ?, expert_voice = ?, student_voice = ?, updated_at = ? WHERE id = ?");
        q.bind(1, voices.presenter);
        q.bind(2, voices.expert);
        q.bind(3, voices.student);
        q.bind(4, static_cast<std::int64_t>(impl_->now()));
        q.bind(5, id);
        q.exec();
        if (changed) {  // old audio was spoken by other voices
            SQLite::Statement clear(*impl_->db, "UPDATE podcast_turns SET audio_hash = '', duration_ms = 0 WHERE podcast_id = ?");
            clear.bind(1, id);
            clear.exec();
            SQLite::Statement ep(*impl_->db,
                                 "UPDATE podcasts SET render_status = 'none', episode_hash = '', episode_ms = 0, render_error_code = '', "
                                 "render_error_message = '' WHERE id = ?");
            ep.bind(1, id);
            ep.exec();
        }
        transaction.commit();
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::finish_podcast(const std::string& id, PodcastStatus status, const std::optional<Error>& error) {
    if (status != PodcastStatus::Failed && status != PodcastStatus::Cancelled) {
        return Error{ErrorCode::InvalidArgument, "finish_podcast only records failure or cancellation"};
    }
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET status = ?, error_code = ?, error_message = ?, updated_at = ? "
                            "WHERE id = ? AND status = 'generating'");
        q.bind(1, std::string(to_string(status)));
        q.bind(2, error ? std::string(to_string(error->code)) : std::string());
        q.bind(3, error ? error->message : std::string());
        q.bind(4, static_cast<std::int64_t>(impl_->now()));
        q.bind(5, id);
        if (q.exec() == 1) return ok();
        if (!podcast_status(*impl_->db, id)) return Error{ErrorCode::NotFound, "no such podcast"};
        return Error{ErrorCode::Conflict, "the podcast has already finished"};
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<PodcastRecord> SqliteLessonRepository::get_podcast(const std::string& id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT status, title, language, host_count, target_minutes, presenter_voice, expert_voice, "
                            "student_voice, error_code, error_message, created_at, updated_at, render_status, episode_hash, episode_ms, "
                            "render_error_code, render_error_message FROM podcasts WHERE id = ?");
        q.bind(1, id);
        if (!q.executeStep()) return Error{ErrorCode::NotFound, "no such podcast"};
        PodcastRecord r;
        r.id = id;
        r.status = podcast_status_from(q.getColumn(0).getString());
        r.title = q.getColumn(1).getString();
        r.language = q.getColumn(2).getString();
        r.host_count = q.getColumn(3).getInt();
        r.target_minutes = q.getColumn(4).getInt();
        r.voices.presenter = q.getColumn(5).getString();
        r.voices.expert = q.getColumn(6).getString();
        r.voices.student = q.getColumn(7).getString();
        r.error_code = q.getColumn(8).getString();
        r.error_message = q.getColumn(9).getString();
        r.created_at = q.getColumn(10).getInt64();
        r.updated_at = q.getColumn(11).getInt64();
        r.render = render_status_from(q.getColumn(12).getString());
        r.episode_hash = q.getColumn(13).getString();
        r.episode_ms = q.getColumn(14).getInt();
        r.render_error_code = q.getColumn(15).getString();
        r.render_error_message = q.getColumn(16).getString();
        SQLite::Statement t(*impl_->db, "SELECT speaker, text, audio_hash, duration_ms FROM podcast_turns WHERE podcast_id = ? ORDER BY idx");
        t.bind(1, id);
        while (t.executeStep()) {
            const auto role = host_role_from_id(t.getColumn(0).getString());
            if (!role) return Error{ErrorCode::Internal, "stored podcast has an unknown speaker"};
            r.turns.push_back({*role, t.getColumn(1).getString()});
            r.audio.push_back({t.getColumn(2).getString(), t.getColumn(3).getInt()});
        }
        return r;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<std::vector<PodcastSummary>> SqliteLessonRepository::list_podcasts(int limit, int offset) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT p.id, p.status, p.title, p.language, p.host_count, p.target_minutes, p.created_at, "
                            "(SELECT COUNT(*) FROM podcast_turns t WHERE t.podcast_id = p.id) "
                            "FROM podcasts p ORDER BY p.created_at DESC, p.id DESC LIMIT ? OFFSET ?");
        q.bind(1, std::clamp(limit, 1, 100));
        q.bind(2, std::max(offset, 0));
        std::vector<PodcastSummary> out;
        while (q.executeStep()) {
            PodcastSummary s;
            s.id = q.getColumn(0).getString();
            s.status = podcast_status_from(q.getColumn(1).getString());
            s.title = q.getColumn(2).getString();
            s.language = q.getColumn(3).getString();
            s.host_count = q.getColumn(4).getInt();
            s.target_minutes = q.getColumn(5).getInt();
            s.created_at = q.getColumn(6).getInt64();
            s.turn_count = q.getColumn(7).getInt();
            out.push_back(std::move(s));
        }
        return out;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::remove_podcast(const std::string& id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db, "DELETE FROM podcasts WHERE id = ?");
        q.bind(1, id);
        if (q.exec() == 0) return Error{ErrorCode::NotFound, "no such podcast"};
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<bool> SqliteLessonRepository::audio_in_use(const std::string& hash) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "SELECT 1 WHERE EXISTS (SELECT 1 FROM segments WHERE audio_hash = ?1) "
                            "OR EXISTS (SELECT 1 FROM tutor_turns WHERE audio_hash = ?1) "
                            "OR EXISTS (SELECT 1 FROM podcast_turns WHERE audio_hash = ?1) "
                            "OR EXISTS (SELECT 1 FROM podcasts WHERE episode_hash = ?1)");
        q.bind(1, hash);
        return q.executeStep();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<int> SqliteLessonRepository::fail_interrupted_podcasts() {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Transaction transaction(*impl_->db);
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET status = 'failed', error_code = 'internal', error_message = 'interrupted', "
                            "updated_at = ? WHERE status = 'generating'");
        q.bind(1, static_cast<std::int64_t>(impl_->now()));
        int count = q.exec();
        SQLite::Statement r(*impl_->db,
                            "UPDATE podcasts SET render_status = 'failed', render_error_code = 'internal', "
                            "render_error_message = 'interrupted', updated_at = ? WHERE render_status = 'rendering'");
        r.bind(1, static_cast<std::int64_t>(impl_->now()));
        count += r.exec();
        transaction.commit();
        return count;
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::begin_render(const std::string& id) {
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET render_status = 'rendering', episode_hash = '', episode_ms = 0, "
                            "render_error_code = '', render_error_message = '', updated_at = ? "
                            "WHERE id = ? AND status = 'ready' AND render_status != 'rendering'");
        q.bind(1, static_cast<std::int64_t>(impl_->now()));
        q.bind(2, id);
        if (q.exec() == 1) return ok();
        auto status = podcast_status(*impl_->db, id);
        if (!status) return status.error();
        return Error{ErrorCode::Conflict, *status == PodcastStatus::Ready ? "the episode is already being voiced"
                                                                         : "the script is not ready yet"};
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::set_turn_audio(const std::string& id, int index, const TurnAudio& audio) {
    const std::lock_guard lock(impl_->mutex);
    try {
        if (!podcast_status(*impl_->db, id)) return Error{ErrorCode::NotFound, "no such podcast"};
        if (!is_rendering(*impl_->db, id)) return Error{ErrorCode::Conflict, "the episode is not being voiced"};
        SQLite::Statement q(*impl_->db, "UPDATE podcast_turns SET audio_hash = ?, duration_ms = ? WHERE podcast_id = ? AND idx = ?");
        q.bind(1, audio.hash);
        q.bind(2, audio.duration_ms);
        q.bind(3, id);
        q.bind(4, index);
        if (q.exec() != 1) return Error{ErrorCode::InvalidArgument, "no such turn"};
        return ok();
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

Result<void> SqliteLessonRepository::finish_render(const std::string& id, RenderStatus status, const std::string& episode_hash,
                                                   int episode_ms, const std::optional<Error>& error) {
    if (status == RenderStatus::None || status == RenderStatus::Rendering) {
        return Error{ErrorCode::InvalidArgument, "finish_render needs a final status"};
    }
    if (status == RenderStatus::Done && episode_hash.empty()) return Error{ErrorCode::InvalidArgument, "a finished episode needs its audio"};
    const std::lock_guard lock(impl_->mutex);
    try {
        SQLite::Statement q(*impl_->db,
                            "UPDATE podcasts SET render_status = ?, episode_hash = ?, episode_ms = ?, render_error_code = ?, "
                            "render_error_message = ?, updated_at = ? WHERE id = ? AND render_status = 'rendering'");
        q.bind(1, std::string(to_string(status)));
        q.bind(2, status == RenderStatus::Done ? episode_hash : std::string());
        q.bind(3, status == RenderStatus::Done ? episode_ms : 0);
        q.bind(4, error ? std::string(to_string(error->code)) : std::string());
        q.bind(5, error ? error->message : std::string());
        q.bind(6, static_cast<std::int64_t>(impl_->now()));
        q.bind(7, id);
        if (q.exec() == 1) return ok();
        if (!podcast_status(*impl_->db, id)) return Error{ErrorCode::NotFound, "no such podcast"};
        return Error{ErrorCode::Conflict, "the episode is not being voiced"};
    } catch (const std::exception& e) {
        return db_error(e);
    }
}

}  // namespace podclass::storage
