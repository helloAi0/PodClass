// podcast_events.hpp - the events of an episode's audio rendering (Server-Sent Events payloads).
//
//   podcast.turn.ready   {"index","speaker","audio_url","duration_ms","reused"}   after each turn is voiced
//   podcast.rendered     {"status":"rendered","audio_url","duration_ms","turn_count"}   terminal
//   podcast.failed       {"status":"failed","error":{"code","message"}}               terminal
//   podcast.cancelled    {"status":"cancelled"}                                      terminal
#pragma once

#include <string>
#include <vector>

#include "services/event_hub.hpp"
#include "storage/podcast_repository.hpp"

namespace podclass::services {

[[nodiscard]] std::string audio_url_for(const std::string& hash);  // "/api/v1/audio/<hash>.wav"
[[nodiscard]] std::string podcast_turn_event_data(int index, HostRole speaker, const storage::TurnAudio& audio, bool reused);
[[nodiscard]] std::string podcast_rendered_event_data(const std::string& episode_hash, int duration_ms, int turn_count);
[[nodiscard]] std::string podcast_failed_event_data(const std::string& code, const std::string& message);
[[nodiscard]] std::string podcast_cancelled_event_data();

// What the live stream said, rebuilt from the database (same ids and data) for an episode no longer in memory.
// Empty when nothing has been voiced.
[[nodiscard]] std::vector<LessonEvent> replay_podcast_events(const storage::PodcastRecord& record);

}  // namespace podclass::services
