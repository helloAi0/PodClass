// podcast_engine.hpp - notes in, validated multi-host PodcastScript out (Module G).
//
//   notes ──► limits ──► prompt (roles, word budget) ──► LLM ──► parse + validate ──► PodcastScript
//                                                         ▲                │ problems
//                                                         └── one repair ◄─┘
//
// The notes are untrusted data (wrapped in <source_material>, tags neutralised). The model has no tools, its answer
// is forced into a JSON schema and then checked by podcast_validator before anything is voiced.
#pragma once

#include <memory>
#include <stop_token>
#include <string>
#include <string_view>

#include "domain/podcast.hpp"
#include "domain/result.hpp"
#include "providers/llm_provider.hpp"

namespace podclass::services {

// Speaking pace used to turn "minutes" into a word budget. Task 6 measured the Kokoro voices on six rendered
// episodes (2 and 3 hosts, 1 to 10 minutes, hand-written English scripts): 197 to 206 words per minute including
// the 400 ms pauses (209 to 217 without). 200 puts those episodes within about 3% of target; the earlier 180 left
// them 4 to 13% short. Scripts written by a real model, and Hindi, are not measured yet.
inline constexpr int kPodcastWordsPerMinute = 200;
inline constexpr int kMinPodcastMinutes = 1;
inline constexpr int kMaxPodcastMinutes = 30;

struct PodcastOptions {
    std::string language = "en";  // en | hi  (Hinglish podcasts are not supported yet)
    int host_count = 3;           // 2 or 3
    int target_minutes = 5;       // 1..30
};

struct GeneratedPodcast {
    PodcastScript script;
    int attempts = 0;  // 1, or 2 when the repair was needed
    std::string model;
    int input_tokens = 0;
    int output_tokens = 0;
    int target_words = 0;
    // True when the script is within 25 % of the word budget. Outside that range the script is still returned
    // (it is valid) but the caller can tell the user the episode will be shorter or longer than asked.
    bool near_target = true;
};

[[nodiscard]] int podcast_target_words(int minutes) noexcept;

[[nodiscard]] std::string build_podcast_system_instruction(const PodcastOptions& options);
[[nodiscard]] std::string build_podcast_repair_content(std::string_view notes, std::string_view previous_answer,
                                                       const std::string& problems);

class PodcastEngine {
public:
    explicit PodcastEngine(std::shared_ptr<providers::ILLMProvider> llm);

    // Cheap checks: empty or too long notes, bad language, host count or minutes. No LLM call is made on failure.
    [[nodiscard]] static Result<void> validate_request(std::string_view notes, const PodcastOptions& options);

    // Errors: InvalidArgument, ParseError (still invalid after the repair), Cancelled, or any provider error.
    [[nodiscard]] Result<GeneratedPodcast> generate(std::string_view notes, const PodcastOptions& options,
                                                    std::stop_token token) const;

private:
    std::shared_ptr<providers::ILLMProvider> llm_;
};

}  // namespace podclass::services
