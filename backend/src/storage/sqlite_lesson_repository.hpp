// sqlite_lesson_repository.hpp - ILessonRepository on SQLite (via SQLiteCpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

#include "storage/lesson_repository.hpp"
#include "storage/tutor_repository.hpp"

namespace podclass::storage {

struct SqliteOptions {
    // ":memory:" gives a private throw-away database (tests).
    std::filesystem::path path = ":memory:";
    // Seconds since the Unix epoch; injectable so tests need no sleeping.
    std::function<std::int64_t()> now;  // default: system clock
};

class SqliteLessonRepository final : public ILessonRepository, public ITutorRepository {
public:
    // Opens (creating if needed) the database and applies pending migrations.
    // Fails if the file is not a database, or was written by a NEWER PodClass.
    [[nodiscard]] static Result<std::unique_ptr<SqliteLessonRepository>> open(
        SqliteOptions options);
    ~SqliteLessonRepository() override;

    Result<void> create(const NewLesson& lesson) override;
    Result<void> set_title(const std::string& id, const std::string& title) override;
    Result<void> add_segment(const std::string& id, const StoredSegment& segment) override;
    Result<void> finish(const std::string& id, LessonStatus status,
                        const std::optional<Error>& error) override;
    Result<LessonRecord> get(const std::string& id) override;
    Result<std::vector<LessonSummary>> list(int limit, int offset) override;
    Result<void> remove(const std::string& id) override;
    Result<int> fail_interrupted() override;

    // ITutorRepository
    Result<std::optional<TutorSession>> load_session(const std::string& lesson_id) override;
    Result<void> save_session(const std::string& lesson_id, const TutorSession& session) override;
    Result<std::vector<std::string>> lessons_in_state(TutorState state) override;
    Result<void> add_turn(const std::string& lesson_id, const StoredTurn& turn) override;
    Result<void> finish_turn(const std::string& lesson_id, std::uint64_t job_id,
                             const TurnOutcome& outcome) override;
    Result<std::vector<StoredTurn>> turns(const std::string& lesson_id) override;
    Result<int> fail_pending_turns() override;

    // Schema version stored in the file (PRAGMA user_version).
    [[nodiscard]] int schema_version();
    // The version this build of PodClass writes.
    [[nodiscard]] static int latest_schema_version() noexcept;

private:
    struct Impl;
    explicit SqliteLessonRepository(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace podclass::storage
