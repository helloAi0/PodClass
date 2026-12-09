// tutor_json.hpp - the JSON shape of a tutor session (API_SPECIFICATION.md, tutor endpoints).
#pragma once

#include <nlohmann/json.hpp>

#include "services/tutor_service.hpp"

namespace podclass::services {

// {"state","current_segment","segments_ready","generation_finished","generation_failed",
//  "resume_point":{segment_index,offset_ms}|null,"active_answer":<id>|null,
//  "answers":[{"id","question","style","status","about":{...}|null,"display_text","spoken_text",
//              "audio_url"|null,"duration_ms","error"|null}],
//  "resume_at":{...}   <- only in the answer to POST .../resume }
[[nodiscard]] nlohmann::json tutor_view_to_json(const TutorView& view);

}  // namespace podclass::services
