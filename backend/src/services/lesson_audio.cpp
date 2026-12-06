#include "services/lesson_audio.hpp"

#include <cstdio>

#include "audio/wav_writer.hpp"

namespace podclass::services {

Result<std::vector<SegmentAudio>> render_lesson_audio(const Lesson& lesson,
                                                      providers::ITTSEngine& engine,
                                                      const std::filesystem::path& out_dir,
                                                      const VoiceOptions& voice,
                                                      std::stop_token token) {
    std::vector<SegmentAudio> result;
    result.reserve(lesson.segments.size());
    for (std::size_t i = 0; i < lesson.segments.size(); ++i) {
        if (token.stop_requested()) {
            return Error{ErrorCode::Cancelled, "audio generation was cancelled"};
        }
        const Segment& segment = lesson.segments[i];
        if (segment.spoken_text.empty()) {
            return Error{ErrorCode::InvalidArgument,
                         "segment " + std::to_string(i + 1) + " has no spoken_text"};
        }
        providers::TtsRequest request;
        request.text = segment.spoken_text;
        request.language = lesson.language;
        request.speaker_id = voice.speaker_id;
        request.speed = voice.speed;
        auto clip = engine.synthesize(request, token);
        if (!clip) {
            return clip.error();
        }

        char name[96];
        std::snprintf(name, sizeof(name), "segment-%02zu-%s.wav", i + 1,
                      std::string(to_string(segment.kind)).c_str());
        const auto file = out_dir / name;
        if (auto written = audio::write_wav_file(file, *clip); !written) {
            return written.error();
        }
        result.push_back({i, segment.kind, file, clip->duration_seconds()});
    }
    return result;
}

}  // namespace podclass::services
