#include "domain/podcast.hpp"

#include <algorithm>
#include <set>

#include "domain/voice.hpp"

namespace podclass {
namespace {

Error bad(std::string m) { return Error{ErrorCode::InvalidArgument, std::move(m)}; }

// Defaults per language: every role gets a different voice, mixing male and female voices where the library has them.
struct Defaults {
    std::string_view language, presenter, expert, student;
};
constexpr std::array<Defaults, 2> kDefaults{{{"en", "en-maya", "en-daniel", "en-eli"}, {"hi", "hi-asha", "hi-ravi", "hi-meera"}}};

}  // namespace

std::string_view to_id(HostRole role) noexcept {
    switch (role) {
        case HostRole::Presenter: return "presenter";
        case HostRole::Expert: return "expert";
        case HostRole::Student: return "student";
    }
    return "presenter";
}

std::optional<HostRole> host_role_from_id(std::string_view id) noexcept {
    for (const auto role : {HostRole::Presenter, HostRole::Expert, HostRole::Student}) {
        if (to_id(role) == id) return role;
    }
    return std::nullopt;
}

std::string_view role_title(HostRole role) noexcept {
    switch (role) {
        case HostRole::Presenter: return "Presenter";
        case HostRole::Expert: return "Expert";
        case HostRole::Student: return "Curious student";
    }
    return "Presenter";
}

std::string_view role_goal(HostRole role) noexcept {
    switch (role) {
        case HostRole::Presenter:
            return "welcomes the listener, keeps the conversation on the topic, moves it forward and ends with a short summary";
        case HostRole::Expert:
            return "explains the ideas accurately with one concrete example at a time, and admits what is uncertain";
        case HostRole::Student:
            return "asks the questions a beginner would ask, says back what was understood in their own words, and sometimes gets it slightly wrong so the expert can correct it";
    }
    return "";
}

std::vector<HostRole> hosts_for(int host_count) {
    if (host_count == 2) return {HostRole::Presenter, HostRole::Expert};
    if (host_count == 3) return {HostRole::Presenter, HostRole::Expert, HostRole::Student};
    return {};
}

std::size_t count_words(std::string_view text) noexcept {
    std::size_t words = 0;
    bool in_word = false;
    for (const char c : text) {
        const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
        if (!space && !in_word) ++words;
        in_word = !space;
    }
    return words;
}

std::size_t total_words(const PodcastScript& script) noexcept {
    std::size_t n = 0;
    for (const auto& t : script.turns) n += count_words(t.text);
    return n;
}

std::vector<HostRole> speakers_in(const PodcastScript& script) {
    std::vector<HostRole> out;
    for (const auto role : {HostRole::Presenter, HostRole::Expert, HostRole::Student}) {
        if (std::any_of(script.turns.begin(), script.turns.end(), [&](const PodcastTurn& t) { return t.speaker == role; })) out.push_back(role);
    }
    return out;
}

const std::string& HostVoices::for_role(HostRole role) const noexcept {
    switch (role) {
        case HostRole::Presenter: return presenter;
        case HostRole::Expert: return expert;
        case HostRole::Student: return student;
    }
    return presenter;
}

Result<HostVoices> assign_host_voices(std::string_view language, int host_count, const HostVoices& requested) {
    const auto roles = hosts_for(host_count);
    if (roles.empty()) return bad("An episode has 2 or 3 hosts.");
    if (language != "en" && language != "hi") return bad("Podcast episodes can be made in English or Hindi.");
    const Defaults* defaults = nullptr;
    for (const auto& d : kDefaults) {
        if (d.language == language) defaults = &d;
    }
    if (defaults == nullptr) return bad("Podcast episodes can be made in English or Hindi.");

    HostVoices out;
    std::set<std::string> used;
    auto slot = [&](HostRole role) -> std::string& {
        return role == HostRole::Presenter ? out.presenter : role == HostRole::Expert ? out.expert : out.student;
    };
    // First the voices the student chose: they must exist, speak the language and differ from each other.
    for (const auto role : roles) {
        const std::string& asked = requested.for_role(role);
        if (asked.empty()) continue;
        const Voice* voice = VoiceLibrary::find(asked);
        if (voice == nullptr) return bad("Unknown voice for the " + std::string(role_title(role)) + ".");
        if (!VoiceLibrary::speaks(*voice, language)) return bad(std::string(voice->name) + " does not speak this language.");
        if (!used.insert(asked).second) return bad("Each host needs a different voice, so listeners can tell them apart.");
        slot(role) = asked;
    }
    // Then the others: the role's usual voice, or the next unused voice of the language.
    for (const auto role : roles) {
        if (!slot(role).empty()) continue;
        const std::string_view usual = role == HostRole::Presenter ? defaults->presenter : role == HostRole::Expert ? defaults->expert : defaults->student;
        std::string pick;
        if (used.count(std::string(usual)) == 0) pick = std::string(usual);
        for (const auto& v : VoiceLibrary::all()) {
            if (!pick.empty()) break;
            if (VoiceLibrary::speaks(v, language) && used.count(std::string(v.id)) == 0) pick = std::string(v.id);
        }
        if (pick.empty()) return bad("There are not enough different voices for this language.");
        used.insert(pick);
        slot(role) = pick;
    }
    return out;
}

}  // namespace podclass
