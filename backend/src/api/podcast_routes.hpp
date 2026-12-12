// podcast_routes.hpp - the podcast studio endpoints (script side; audio rendering is added in the next task).
//
//   POST   /api/v1/podcasts              {"notes","language","hosts","minutes","voices":{...}} -> 202 {"id",...}
//   GET    /api/v1/podcasts              ?limit=20&offset=0 -> newest first
//   GET    /api/v1/podcasts/{id}         -> episode with its script (poll while "generating")
//   PUT    /api/v1/podcasts/{id}/script  {"title","language","turns":[{"speaker","text"}]} -> the saved episode
//   PUT    /api/v1/podcasts/{id}/voices  {"presenter","expert","student"} (only the ones to change) -> the voices
//   POST   /api/v1/podcasts/{id}/cancel  -> 202
//   POST   /api/v1/podcasts/{id}/render  -> 202 (voice the script; 503 if this server has no voice for the language)
//   POST   /api/v1/podcasts/{id}/render/cancel -> 202
//   GET    /api/v1/podcasts/{id}/events  Server-Sent Events: podcast.turn.ready ... podcast.rendered
//   DELETE /api/v1/podcasts/{id}         -> 204 (409 while generating or being voiced: cancel first)
// The finished episode and every turn are WAV files served by GET /api/v1/audio/{hash}.wav (with Range support).
#pragma once

#include <memory>

#include <chrono>

#include "api/router.hpp"
#include "services/event_hub.hpp"
#include "services/podcast_service.hpp"
#include "storage/podcast_repository.hpp"

namespace podclass::api {

[[nodiscard]] nlohmann::json podcast_to_json(const storage::PodcastRecord& record);

struct PodcastRouteOptions {
    std::size_t max_streams = 8;  // open SSE connections; each holds a server worker thread
    std::chrono::milliseconds keepalive{15000};
};

// `hub` may be null: the events route then replays from the database only.
void register_podcast_routes(Router& router, std::shared_ptr<services::PodcastService> service,
                             std::shared_ptr<storage::IPodcastRepository> repository,
                             std::shared_ptr<services::EventHub> hub = nullptr, PodcastRouteOptions options = {});

}  // namespace podclass::api
