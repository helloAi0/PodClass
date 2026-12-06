#include "services/lesson_audio.hpp"

#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>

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

Result<void> write_manifest(const Lesson& lesson, const std::vector<SegmentAudio>& audio,
                            const std::filesystem::path& out_dir) {
    if (audio.size() != lesson.segments.size()) {
        return Error{ErrorCode::InvalidArgument, "audio and lesson segment counts differ"};
    }
    nlohmann::json doc = to_json(lesson);
    for (std::size_t i = 0; i < audio.size(); ++i) {
        doc["segments"][i]["audio_file"] = audio[i].file.filename().string();
        doc["segments"][i]["duration_seconds"] = audio[i].duration_seconds;
    }
    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);
    const auto path = out_dir / "manifest.json";
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return Error{ErrorCode::Internal, "cannot write " + path.string()};
    }
    file << doc.dump(2) << '\n';
    file.flush();
    if (!file) {
        return Error{ErrorCode::Internal, "write failed for " + path.string()};
    }
    return ok();
}

}  // namespace podclass::services
