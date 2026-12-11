// podcast.hpp - Module G: a multi-host podcast script and its voices.
//
// An episode is a conversation between 2 or 3 hosts. The hosts are ROLES, not people:
//   presenter        opens the episode, steers, summarises
//   expert           explains the topic accurately
//   student          (3-host episodes) the curious learner who asks what a listener would ask
// Every role is spoken by a different voice from the Voice Library (ADR 0007), so a listener can tell who is
// talking. A script is plain data: the student may edit every line before it is rendered to audio.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domain/result.hpp"

namespace podclass {

enum class HostRole { Presenter, Expert, Student };

[[nodiscard]] std::string_view to_id(HostRole role) noexcept;           // "presenter" | "expert" | "student"
[[nodiscard]] std::optional<HostRole> host_role_from_id(std::string_view id) noexcept;
[[nodiscard]] std::string_view role_title(HostRole role) noexcept;      // "Presenter" | "Expert" | "Curious student"
[[nodiscard]] std::string_view role_goal(HostRole role) noexcept;       // one line, used in the prompt
// The roles taking part: 2 hosts = presenter + expert, 3 hosts = + student. Anything else: empty.
[[nodiscard]] std::vector<HostRole> hosts_for(int host_count);

struct PodcastTurn {
    HostRole speaker = HostRole::Presenter;
    std::string text;  // exactly what is spoken: plain words, no LaTeX, no markdown, no stage directions
};

struct PodcastScript {
    std::string title;
    std::string language;  // "en" | "hi" (Hinglish episodes are not supported yet)
    std::vector<PodcastTurn> turns;
};

[[nodiscard]] std::size_t count_words(std::string_view text) noexcept;
[[nodiscard]] std::size_t total_words(const PodcastScript& script) noexcept;
// Hosts that actually speak in the script, in role order.
[[nodiscard]] std::vector<HostRole> speakers_in(const PodcastScript& script);

// Which voice speaks which role. Ids come from the VoiceLibrary.
struct HostVoices {
    std::string presenter;
    std::string expert;
    std::string student;  // empty for 2-host episodes

    [[nodiscard]] const std::string& for_role(HostRole role) const noexcept;
};

// Chooses voices for the hosts of an episode: `requested` entries that are not empty are used (they must exist,
// speak the language and be different from each other); the rest get the default for that role and language.
// InvalidArgument (HTTP 400) with a plain message otherwise.
[[nodiscard]] Result<HostVoices> assign_host_voices(std::string_view language, int host_count, const HostVoices& requested = {});

}  // namespace podclass
