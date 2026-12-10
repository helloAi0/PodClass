// lesson_repository.hpp - where lessons live. The interface lets services be
// tested with an in-memory SQLite and lets PostgreSQL replace SQLite later
// (ARCHITECTURE.md: "SQLite -> PostgreSQL") without touching handlers.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domain/lesson.hpp"
#include "domain/result.hpp"

namespace podclass::storage {

enum class LessonStatus { Generating, Completed, Failed, Cancelled };

[[nodiscard]] std::string_view to_string(LessonStatus status) noexcept;
[[nodiscard]] std::optional<LessonStatus> lesson_status_from_string(std::string_view text) noexcept;

struct NewLesson {
    std::string id;        // from util::new_lesson_id()
    std::string language;  // "en" | "hi" | "hinglish"
    std::string level;
    std::string voice;     // voice persona id (voice.hpp); empty = the language's default
};

struct StoredSegment {
    int index = 0;  // 0-based, unique within a lesson
    SegmentKind kind{SegmentKind::Introduction};
    std::string display_text;
    std::string spoken_text;
    std::string audio_hash;  // sha-256 hex of the audio file; empty until voiced
    int duration_ms = 0;
};

struct LessonRecord {
    std::string id;
    LessonStatus status{LessonStatus::Generating};
    std::string title;
    std::string language;
    std::string level;
    std::string voice;            // persona id, empty for lessons made before voices were stored
    std::string error_code;       // when Failed
    std::string error_message;    // when Failed
    std::int64_t created_at = 0;  // Unix seconds, UTC
    std::int64_t updated_at = 0;
    std::vector<StoredSegment> segments;  // ordered by index
};

struct LessonSummary {
    std::string id;
    LessonStatus status{LessonStatus::Generating};
    std::string title;
    std::string language;
    std::string level;
    std::int64_t created_at = 0;
    int segment_count = 0;
};

class ILessonRepository {
public:
    virtual ~ILessonRepository() = default;

    // Conflict if the id exists. New lessons start as Generating.
    virtual Result<void> create(const NewLesson& lesson) = 0;
    virtual Result<void> set_title(const std::string& id, const std::string& title) = 0;
    // NotFound (no such lesson) or Conflict (segment index already stored).
    virtual Result<void> add_segment(const std::string& id, const StoredSegment& segment) = 0;
    // Moves Generating -> Completed/Failed/Cancelled exactly once; a lesson that
    // already finished answers Conflict, so a late "cancel" cannot undo a success.
    virtual Result<void> finish(const std::string& id, LessonStatus status,
                                const std::optional<Error>& error) = 0;
    virtual Result<LessonRecord> get(const std::string& id) = 0;
    // Newest first.
    virtual Result<std::vector<LessonSummary>> list(int limit, int offset) = 0;
    virtual Result<void> remove(const std::string& id) = 0;  // NotFound if absent
    // After a crash or restart, lessons still "generating" will never finish.
    // Marks them Failed("interrupted"); returns how many.
    virtual Result<int> fail_interrupted() = 0;

protected:
    ILessonRepository() = default;
    ILessonRepository(const ILessonRepository&) = default;
    ILessonRepository& operator=(const ILessonRepository&) = default;
};

}  // namespace podclass::storage
