// podcast_service.hpp - creates podcast episodes in the background and lets the person edit them.
//
//   POST -> start() -> row "generating" -> [worker] notes -> PodcastScript -> row "ready" (script stored)
//   PUT script / voices -> edit_script() / change_voices() on a "ready" episode
//
// Rendering the script to audio is the next task (Task 4); here the episode is text plus the voices chosen for it.
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "domain/podcast.hpp"
#include "domain/result.hpp"
#include "jobs/job_pool.hpp"
#include "services/podcast_engine.hpp"
#include "storage/podcast_repository.hpp"

namespace podclass::services {

struct PodcastRequest {
    std::string notes;
    PodcastOptions options;
    HostVoices voices;  // empty entries get the default voice for that role
};

struct PodcastServiceOptions {
    std::size_t workers = 1;      // scripts are long; one at a time keeps a free model quota usable
    std::size_t max_queued = 8;
};

class PodcastService {
public:
    PodcastService(std::shared_ptr<storage::IPodcastRepository> repository, std::shared_ptr<providers::ILLMProvider> llm,
                   PodcastServiceOptions options);
    ~PodcastService();

    // InvalidArgument (bad input or voices, nothing stored), RateLimited (queue full; row removed), Cancelled.
    [[nodiscard]] Result<std::string> start(const PodcastRequest& request);
    // NotFound, Conflict (already finished).
    [[nodiscard]] Result<void> cancel(const std::string& id);
    // Replaces the script of a ready episode with the person's edit. `script_json` is {"title","language","turns"}.
    // NotFound, Conflict (not ready), ParseError (the script breaks a rule; the message lists every problem).
    [[nodiscard]] Result<void> edit_script(const std::string& id, std::string_view script_json);
    // Changes the voices named in `requested` (empty entries keep the current voice).
    // NotFound, Conflict (not ready), InvalidArgument (unknown voice, wrong language, two hosts with one voice).
    [[nodiscard]] Result<HostVoices> change_voices(const std::string& id, const HostVoices& requested);
    [[nodiscard]] Result<int> recover();
    void shutdown() { pool_.shutdown(); }

private:
    void run(const std::string& id, const PodcastRequest& request, std::stop_token token);
    void finish_with(const std::string& id, const Error& error);

    std::shared_ptr<storage::IPodcastRepository> repository_;
    PodcastEngine engine_;
    jobs::JobPool pool_;  // last: destroyed (and joined) first
};

}  // namespace podclass::services
