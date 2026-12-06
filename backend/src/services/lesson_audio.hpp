// lesson_audio.hpp - turn a validated Lesson into one WAV file per segment.
// Only spoken_text is voiced; display_text (LaTeX, code) is never sent to TTS.
#pragma once

#include <filesystem>
#include <stop_token>
#include <string>
#include <vector>

#include "domain/lesson.hpp"
#include "domain/result.hpp"
#include "providers/tts_engine.hpp"

namespace podclass::services {

struct SegmentAudio {
    std::size_t index = 0;  // 0-based position in the lesson
    SegmentKind kind{SegmentKind::Introduction};
    std::filesystem::path file;
    double duration_seconds = 0.0;
};

struct VoiceOptions {
    int speaker_id = 0;
    float speed = 1.0F;
};

// Files are named segment-01-introduction.wav, segment-02-intuition.wav, ...
// in `out_dir` (created if needed). Stops at the first failure and returns its
// error; checks `token` between segments so an interrupt wastes no more work.
[[nodiscard]] Result<std::vector<SegmentAudio>> render_lesson_audio(
    const Lesson& lesson, providers::ITTSEngine& engine, const std::filesystem::path& out_dir,
    const VoiceOptions& voice, std::stop_token token);

// Writes <out_dir>/manifest.json: the lesson plus, per segment, its WAV file
// name and duration. Phase 3's server and the web player read this shape.
[[nodiscard]] Result<void> write_manifest(const Lesson& lesson,
                                          const std::vector<SegmentAudio>& audio,
                                          const std::filesystem::path& out_dir);

}  // namespace podclass::services
