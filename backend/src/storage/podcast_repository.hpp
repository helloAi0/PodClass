// podcast_repository.hpp - where podcast episodes (script, hosts, voices) live.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domain/podcast.hpp"
#include "domain/result.hpp"

namespace podclass::storage {

enum class PodcastStatus { Generating, Ready, Failed, Cancelled };

[[nodiscard]] std::string_view to_string(PodcastStatus status) noexcept;

struct NewPodcast {
    std::string id;  // util::new_podcast_id()
    std::string language;
    int host_count = 3;
    int target_minutes = 5;
    HostVoices voices;
};

struct PodcastRecord {
    std::string id;
    PodcastStatus status{PodcastStatus::Generating};
    std::string title;
    std::string language;
    int host_count = 3;
    int target_minutes = 5;
    HostVoices voices;
    std::string error_code;
    std::string error_message;
    std::int64_t created_at = 0;
    std::int64_t updated_at = 0;
    std::vector<PodcastTurn> turns;  // in speaking order
};

struct PodcastSummary {
    std::string id;
    PodcastStatus status{PodcastStatus::Generating};
    std::string title;
    std::string language;
    int host_count = 3;
    int target_minutes = 5;
    std::int64_t created_at = 0;
    int turn_count = 0;
};

class IPodcastRepository {
public:
    virtual ~IPodcastRepository() = default;

    // Conflict if the id exists. New episodes start as Generating, without a script.
    virtual Result<void> create_podcast(const NewPodcast& podcast) = 0;
    // The model's script: Generating -> Ready (Conflict if the episode already finished).
    virtual Result<void> save_generated(const std::string& id, const PodcastScript& script) = 0;
    // The person's edit: replaces title and turns of a Ready episode (Conflict while generating or failed).
    virtual Result<void> replace_script(const std::string& id, const PodcastScript& script) = 0;
    // Changes who speaks which role in a Ready episode.
    virtual Result<void> set_voices(const std::string& id, const HostVoices& voices) = 0;
    // Generating -> Failed/Cancelled exactly once (Conflict otherwise).
    virtual Result<void> finish_podcast(const std::string& id, PodcastStatus status, const std::optional<Error>& error) = 0;
    virtual Result<PodcastRecord> get_podcast(const std::string& id) = 0;
    virtual Result<std::vector<PodcastSummary>> list_podcasts(int limit, int offset) = 0;  // newest first
    virtual Result<void> remove_podcast(const std::string& id) = 0;
    virtual Result<int> fail_interrupted_podcasts() = 0;

protected:
    IPodcastRepository() = default;
    IPodcastRepository(const IPodcastRepository&) = default;
    IPodcastRepository& operator=(const IPodcastRepository&) = default;
};

}  // namespace podclass::storage
