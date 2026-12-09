// tutor_routes.hpp - Module B over HTTP (ARCHITECTURE.md 5.2).
//
//   GET  /api/v1/lessons/{id}/tutor                 state + every question/answer (poll for answers)
//   POST /api/v1/lessons/{id}/tutor/segment-finished {"index"}                      -> 200
//   POST /api/v1/lessons/{id}/tutor/interrupt        {"segment_index","offset_ms"}  -> 200
//   POST /api/v1/lessons/{id}/tutor/questions        {"question","style"?}          -> 202
//   POST /api/v1/lessons/{id}/tutor/resume           -> 200 with "resume_at"
//
// Every reply is the full tutor JSON (services/tutor_json.hpp), so the client has one shape to read.
// Answers are delivered by polling GET .../tutor: the lesson's event stream ends when the lesson
// ends, but questions can be asked after that. Replies are `Cache-Control: no-store`.
#pragma once

#include <memory>

#include "api/router.hpp"
#include "services/tutor_service.hpp"

namespace podclass::api {

void register_tutor_routes(Router& router, std::shared_ptr<services::TutorService> service);

}  // namespace podclass::api
