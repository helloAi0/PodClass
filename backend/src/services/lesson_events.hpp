// lesson_events.hpp - what the SSE stream says, built in ONE place so live
// events and database replays are byte-identical (and so Last-Event-ID resume
// works across a server restart).
//
//   lesson.title      {"title": "..."}                       (only if a title exists)
//   segment.ready     {segment: index, kind, display_text, spoken_text, audio_url, duration_ms}
//   lesson.completed  {"status":"completed","title":..,"segment_count":N}
//   lesson.failed     {"status":"failed","error":{"code","message"}}
//   lesson.cancelled  {"status":"cancelled"}
#pragma once

#include <string>
#include <vector>

#include "services/event_hub.hpp"
#include "storage/lesson_repository.hpp"

namespace podclass::services {

[[nodiscard]] std::string title_event_data(const std::string& title);
[[nodiscard]] std::string segment_event_data(const storage::StoredSegment& segment);
[[nodiscard]] std::string completed_event_data(const std::string& title, int segment_count);
[[nodiscard]] std::string failed_event_data(const std::string& code, const std::string& message);
[[nodiscard]] std::string cancelled_event_data();

// The events a finished (or partly finished) lesson would have produced, with
// the same ids the live stream used. A lesson still "generating" gets no
// terminal event.
[[nodiscard]] std::vector<LessonEvent> replay_events(const storage::LessonRecord& record);

}  // namespace podclass::services
