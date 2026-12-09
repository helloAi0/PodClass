#include "services/tutor_json.hpp"

namespace podclass::services {
namespace {

using nlohmann::json;

json position_json(const Position& p) {
    return {{"segment_index", p.segment_index}, {"offset_ms", p.offset_ms}};
}

json turn_json(const storage::StoredTurn& t) {
    json out = {{"id", t.job_id},
                {"question", t.question},
                {"style", t.style},
                {"status", std::string(storage::to_string(t.status))},
                {"about", t.about_segment >= 0
                              ? json{{"segment_index", t.about_segment}, {"offset_ms", t.about_offset_ms}}
                              : json(nullptr)},
                {"display_text", t.answer_display},
                {"spoken_text", t.answer_spoken},
                {"audio_url", t.audio_hash.empty() ? json(nullptr) : json("/api/v1/audio/" + t.audio_hash + ".wav")},
                {"duration_ms", t.duration_ms},
                {"error", t.status == storage::TurnStatus::Failed ? json(t.error_message) : json(nullptr)}};
    return out;
}

}  // namespace

json tutor_view_to_json(const TutorView& view) {
    const TutorSession& s = view.session;
    json answers = json::array();
    for (const auto& turn : view.turns) {
        answers.push_back(turn_json(turn));
    }
    json out = {{"state", std::string(to_string(s.state))},
                {"current_segment", s.current_segment},
                {"segments_ready", s.segments_ready},
                {"generation_finished", s.generation_finished},
                {"generation_failed", s.generation_failed},
                {"resume_point", s.resume_point ? position_json(*s.resume_point) : json(nullptr)},
                {"active_answer", s.active_answer_job != 0 ? json(s.active_answer_job) : json(nullptr)},
                {"answers", answers}};
    if (view.resume_at) {
        out["resume_at"] = position_json(*view.resume_at);
    }
    return out;
}

}  // namespace podclass::services
