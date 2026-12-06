#include "storage/sqlite_lesson_repository.hpp"

#include <SQLiteCpp/SQLiteCpp.h>

#include <array>
#include <chrono>
#include <mutex>

namespace podclass::storage {
namespace {

// Migrations: index i upgrades the database from version i to version i+1.
// NEVER edit a migration that has shipped; append a new one.
constexpr std::array<const char*, 1> kMigrations = {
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
    )SQL"};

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
            "INSERT INTO lessons (id, status, language, level, created_at, updated_at) "
            "VALUES (?, 'generating', ?, ?, ?, ?)");
        q.bind(1, lesson.id);
        q.bind(2, lesson.language);
        q.bind(3, lesson.level);
        q.bind(4, static_cast<std::int64_t>(now));
        q.bind(5, static_cast<std::int64_t>(now));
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
                            "created_at, updated_at FROM lessons WHERE id = ?");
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
