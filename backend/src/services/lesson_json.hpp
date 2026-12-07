// lesson_json.hpp - the JSON shapes shared by the REST responses and the SSE events.
#pragma once

#include <nlohmann/json.hpp>

#include "storage/lesson_repository.hpp"

namespace podclass::services {

[[nodiscard]] nlohmann::json segment_to_json(const storage::StoredSegment& segment);
[[nodiscard]] nlohmann::json lesson_to_json(const storage::LessonRecord& record);

}  // namespace podclass::services
