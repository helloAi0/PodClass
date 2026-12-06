// audio_clip.hpp - mono PCM audio in memory, as float samples in [-1, 1].
// This is what every ITTSEngine returns; wav_writer turns it into a file.
#pragma once

#include <cstddef>
#include <vector>

namespace podclass::audio {

struct AudioClip {
    std::vector<float> samples;  // mono, nominally within [-1, 1]
    int sample_rate = 0;         // Hz, e.g. 24000 for Kokoro

    [[nodiscard]] double duration_seconds() const noexcept {
        return sample_rate > 0 ? static_cast<double>(samples.size()) / sample_rate : 0.0;
    }
    [[nodiscard]] bool empty() const noexcept { return samples.empty(); }
};

}  // namespace podclass::audio
