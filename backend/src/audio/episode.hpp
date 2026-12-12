// episode.hpp - joins the spoken turns of a podcast into one WAV file.
//
//   turn WAV ─► parse ─► [pause] ─► turn WAV ─► parse ─► ... ─► one 16-bit mono WAV
//
// Works on 16-bit PCM only (what AudioStore holds), so joining is exact copying: no extra quantisation noise.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "domain/result.hpp"

namespace podclass::audio {

inline constexpr int kTurnPauseMilliseconds = 400;       // between two speakers
inline constexpr double kMaxEpisodeSeconds = 40.0 * 60;  // refuses to build anything longer

struct Pcm16 {
    int sample_rate = 0;
    std::vector<std::int16_t> samples;  // mono
};

// Reads a 16-bit PCM mono WAV (any sample rate). InvalidArgument for anything else or a damaged file.
[[nodiscard]] Result<Pcm16> parse_pcm16_wav(std::span<const std::uint8_t> bytes);

// Builds a WAV from 16-bit samples.
[[nodiscard]] Result<std::vector<std::uint8_t>> encode_pcm16_wav(const Pcm16& pcm);

// Collects turns into one episode. All turns must share one sample rate.
class EpisodeBuilder {
public:
    explicit EpisodeBuilder(int pause_milliseconds = kTurnPauseMilliseconds) : pause_ms_(pause_milliseconds) {}

    // Appends a turn's audio (a pause is inserted before every turn except the first).
    // InvalidArgument: empty turn, rate differs from earlier turns, or the episode would pass kMaxEpisodeSeconds.
    [[nodiscard]] Result<void> add(const Pcm16& turn);

    [[nodiscard]] double duration_seconds() const noexcept;
    [[nodiscard]] Result<std::vector<std::uint8_t>> finish() const;

private:
    int pause_ms_;
    Pcm16 episode_;
};

}  // namespace podclass::audio
