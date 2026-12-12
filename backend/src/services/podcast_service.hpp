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
#include "providers/tts_engine.hpp"
#include "services/event_hub.hpp"
#include "storage/audio_store.hpp"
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

// What rendering audio needs. All optional: without `tts` or `audio` episodes stay text only.
struct PodcastRenderDeps {
    std::shared_ptr<providers::ITTSEngine> tts;
    std::shared_ptr<storage::AudioStore> audio;
    std::shared_ptr<EventHub> hub;  // live "podcast.turn.ready" events; null = replay from the database only
};

class PodcastService {
public:
    PodcastService(std::shared_ptr<storage::IPodcastRepository> repository, std::shared_ptr<providers::ILLMProvider> llm,
                   PodcastServiceOptions options, PodcastRenderDeps render = {});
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
    // Can this server voice an episode written in `language` right now?
    [[nodiscard]] bool can_render(std::string_view language) const noexcept;
    // Voices the script, turn by turn, and joins the turns into one episode (events: podcast.turn.ready ...).
    // NotFound, Conflict (script not ready, or already being voiced), InvalidArgument (cannot voice this language),
    // RateLimited (render queue full).
    [[nodiscard]] Result<void> render(const std::string& id);
    // NotFound, Conflict (not being voiced).
    [[nodiscard]] Result<void> cancel_render(const std::string& id);
    [[nodiscard]] Result<int> recover();
    void shutdown() {
        pool_.shutdown();
        render_pool_.shutdown();
    }

private:
    void run(const std::string& id, const PodcastRequest& request, std::stop_token token);
    void finish_with(const std::string& id, const Error& error);
    void run_render(const std::string& id, std::stop_token token);
    void finish_render_with(const std::string& id, const Error& error);
    void publish(const std::string& id, std::string type, std::string data, bool terminal = false);

    std::shared_ptr<storage::IPodcastRepository> repository_;
    PodcastEngine engine_;
    PodcastRenderDeps render_;
    jobs::JobPool pool_;         // writing scripts
    jobs::JobPool render_pool_;  // voicing episodes; last: destroyed (and joined) first
};

}  // namespace podclass::services
