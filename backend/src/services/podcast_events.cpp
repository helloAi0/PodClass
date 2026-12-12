#include "services/podcast_events.hpp"

#include <nlohmann/json.hpp>

namespace podclass::services {
namespace {

std::string dump(const nlohmann::json& j) { return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); }

}  // namespace

std::string audio_url_for(const std::string& hash) { return "/api/v1/audio/" + hash + ".wav"; }

std::string podcast_turn_event_data(int index, HostRole speaker, const storage::TurnAudio& audio, bool reused) {
    return dump({{"index", index},
                 {"speaker", std::string(to_id(speaker))},
                 {"audio_url", audio_url_for(audio.hash)},
                 {"duration_ms", audio.duration_ms},
                 {"reused", reused}});
}

std::string podcast_rendered_event_data(const std::string& episode_hash, int duration_ms, int turn_count) {
    return dump({{"status", "rendered"}, {"audio_url", audio_url_for(episode_hash)}, {"duration_ms", duration_ms}, {"turn_count", turn_count}});
}

std::string podcast_failed_event_data(const std::string& code, const std::string& message) {
    return dump({{"status", "failed"}, {"error", {{"code", code}, {"message", message}}}});
}

std::string podcast_cancelled_event_data() { return dump({{"status", "cancelled"}}); }

std::vector<LessonEvent> replay_podcast_events(const storage::PodcastRecord& record) {
    std::vector<LessonEvent> events;
    const auto add = [&events](std::string type, std::string data, bool terminal) {
        LessonEvent e;
        e.id = static_cast<int>(events.size()) + 1;
        e.type = std::move(type);
        e.data = std::move(data);
        e.terminal = terminal;
        events.push_back(std::move(e));
    };
    if (record.render == storage::RenderStatus::None) return events;
    for (std::size_t i = 0; i < record.turns.size() && i < record.audio.size(); ++i) {
        if (record.audio[i].hash.empty()) continue;
        add("podcast.turn.ready", podcast_turn_event_data(static_cast<int>(i), record.turns[i].speaker, record.audio[i], false), false);
    }
    switch (record.render) {
        case storage::RenderStatus::Done:
            add("podcast.rendered", podcast_rendered_event_data(record.episode_hash, record.episode_ms, static_cast<int>(record.turns.size())), true);
            break;
        case storage::RenderStatus::Failed:
            add("podcast.failed", podcast_failed_event_data(record.render_error_code, record.render_error_message), true);
            break;
        case storage::RenderStatus::Cancelled:
            add("podcast.cancelled", podcast_cancelled_event_data(), true);
            break;
        case storage::RenderStatus::None:
        case storage::RenderStatus::Rendering:
            break;  // not finished: no terminal event
    }
    return events;
}

}  // namespace podclass::services
