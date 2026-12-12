// sqlite_lesson_repository.hpp - ILessonRepository on SQLite (via SQLiteCpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

#include "storage/audio_usage.hpp"
#include "storage/lesson_repository.hpp"
#include "storage/podcast_repository.hpp"
#include "storage/tutor_repository.hpp"

namespace podclass::storage {

struct SqliteOptions {
    // ":memory:" gives a private throw-away database (tests).
    std::filesystem::path path = ":memory:";
    // Seconds since the Unix epoch; injectable so tests need no sleeping.
    std::function<std::int64_t()> now;  // default: system clock
};

class SqliteLessonRepository final : public ILessonRepository, public ITutorRepository, public IPodcastRepository, public IAudioUsage {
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

    // IPodcastRepository
    Result<void> create_podcast(const NewPodcast& podcast) override;
    Result<void> save_generated(const std::string& id, const PodcastScript& script) override;
    Result<void> replace_script(const std::string& id, const PodcastScript& script) override;
    Result<void> set_voices(const std::string& id, const HostVoices& voices) override;
    Result<void> finish_podcast(const std::string& id, PodcastStatus status, const std::optional<Error>& error) override;
    Result<void> begin_render(const std::string& id) override;
    Result<void> set_turn_audio(const std::string& id, int index, const TurnAudio& audio) override;
    Result<void> finish_render(const std::string& id, RenderStatus status, const std::string& episode_hash, int episode_ms,
                               const std::optional<Error>& error) override;
    Result<PodcastRecord> get_podcast(const std::string& id) override;
    Result<std::vector<PodcastSummary>> list_podcasts(int limit, int offset) override;
    Result<void> remove_podcast(const std::string& id) override;
    Result<int> fail_interrupted_podcasts() override;

    // IAudioUsage
    Result<bool> audio_in_use(const std::string& hash) override;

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
