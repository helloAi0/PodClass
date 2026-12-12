// podcast_routes.hpp - the podcast studio endpoints (script side; audio rendering is added in the next task).
//
//   POST   /api/v1/podcasts              {"notes","language","hosts","minutes","voices":{...}} -> 202 {"id",...}
//   GET    /api/v1/podcasts              ?limit=20&offset=0 -> newest first
//   GET    /api/v1/podcasts/{id}         -> episode with its script (poll while "generating")
//   PUT    /api/v1/podcasts/{id}/script  {"title","language","turns":[{"speaker","text"}]} -> the saved episode
//   PUT    /api/v1/podcasts/{id}/voices  {"presenter","expert","student"} (only the ones to change) -> the voices
//   POST   /api/v1/podcasts/{id}/cancel  -> 202
//   DELETE /api/v1/podcasts/{id}         -> 204 (409 while generating: cancel first)
#pragma once

#include <memory>

#include "api/router.hpp"
#include "services/podcast_service.hpp"
#include "storage/podcast_repository.hpp"

namespace podclass::api {

[[nodiscard]] nlohmann::json podcast_to_json(const storage::PodcastRecord& record);

void register_podcast_routes(Router& router, std::shared_ptr<services::PodcastService> service,
                             std::shared_ptr<storage::IPodcastRepository> repository);

}  // namespace podclass::api
