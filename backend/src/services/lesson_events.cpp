#include "services/lesson_events.hpp"

#include <nlohmann/json.hpp>

#include "services/lesson_json.hpp"

namespace podclass::services {
namespace {

std::string dump(const nlohmann::json& j) {
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace

std::string title_event_data(const std::string& title) {
    return dump({{"title", title}});
}

std::string segment_event_data(const storage::StoredSegment& segment) {
    return dump(segment_to_json(segment));
}

std::string completed_event_data(const std::string& title, int segment_count) {
    return dump({{"status", "completed"}, {"title", title}, {"segment_count", segment_count}});
}

std::string failed_event_data(const std::string& code, const std::string& message) {
    return dump({{"status", "failed"}, {"error", {{"code", code}, {"message", message}}}});
}

std::string cancelled_event_data() {
    return dump({{"status", "cancelled"}});
}

std::vector<LessonEvent> replay_events(const storage::LessonRecord& record) {
    std::vector<LessonEvent> events;
    const auto add = [&events](std::string type, std::string data, bool terminal) {
        LessonEvent e;
        e.id = static_cast<int>(events.size()) + 1;
        e.type = std::move(type);
        e.data = std::move(data);
        e.terminal = terminal;
        events.push_back(std::move(e));
    };
    if (!record.title.empty()) {
        add("lesson.title", title_event_data(record.title), false);
    }
    for (const auto& segment : record.segments) {
        add("segment.ready", segment_event_data(segment), false);
    }
    switch (record.status) {
        case storage::LessonStatus::Completed:
            add("lesson.completed",
                completed_event_data(record.title, static_cast<int>(record.segments.size())), true);
            break;
        case storage::LessonStatus::Failed:
            add("lesson.failed", failed_event_data(record.error_code, record.error_message), true);
            break;
        case storage::LessonStatus::Cancelled:
            add("lesson.cancelled", cancelled_event_data(), true);
            break;
        case storage::LessonStatus::Generating:
            break;
    }
    return events;
}

}  // namespace podclass::services
