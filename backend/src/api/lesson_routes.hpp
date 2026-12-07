// lesson_routes.hpp - the lesson endpoints.
//
//   POST /api/v1/lessons        {"notes","language","level"} -> 202 {"id",...}
//   GET  /api/v1/lessons/{id}   -> lesson with its segments (poll for progress)
//   GET  /api/v1/lessons        ?limit=20&offset=0 -> newest first
//   GET  /api/v1/lessons/{id}/events   Server-Sent Events (Last-Event-ID resumes)
//   POST /api/v1/lessons/{id}/cancel   -> 202 (404 unknown, 409 already finished)
#pragma once

#include <chrono>
#include <memory>

#include "api/router.hpp"
#include "services/event_hub.hpp"
#include "services/lesson_service.hpp"
#include "storage/lesson_repository.hpp"

namespace podclass::api {

struct LessonRouteOptions {
    std::size_t max_streams = 8;  // open SSE connections; each holds a server worker thread
    std::chrono::milliseconds keepalive{15000};
};

// `hub` may be null: the events route then replays from the database only.
void register_lesson_routes(Router& router, std::shared_ptr<services::LessonService> service,
                            std::shared_ptr<storage::ILessonRepository> repository,
                            std::shared_ptr<services::EventHub> hub = nullptr,
                            LessonRouteOptions options = {});

}  // namespace podclass::api
