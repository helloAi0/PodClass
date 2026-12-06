// lesson_routes.hpp - the lesson endpoints.
//
//   POST /api/v1/lessons        {"notes","language","level"} -> 202 {"id",...}
//   GET  /api/v1/lessons/{id}   -> lesson with its segments (poll for progress)
//   GET  /api/v1/lessons        ?limit=20&offset=0 -> newest first
#pragma once

#include <memory>

#include "api/router.hpp"
#include "services/lesson_service.hpp"
#include "storage/lesson_repository.hpp"

namespace podclass::api {

void register_lesson_routes(Router& router, std::shared_ptr<services::LessonService> service,
                            std::shared_ptr<storage::ILessonRepository> repository);

[[nodiscard]] nlohmann::json lesson_to_json(const storage::LessonRecord& record);

}  // namespace podclass::api
