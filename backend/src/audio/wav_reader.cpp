#include "audio/wav_reader.hpp"

#include <cstdint>

namespace podclass::audio {
namespace {

Error bad(std::string m) { return Error{ErrorCode::InvalidArgument, std::move(m)}; }

std::uint32_t le16(std::string_view s, std::size_t i) {
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[i])) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[i + 1])) << 8);
}
std::uint32_t le32(std::string_view s, std::size_t i) { return le16(s, i) | (le16(s, i + 2) << 16); }

}  // namespace

Result<AudioClip> decode_speech_wav(std::string_view in, double max_seconds) {
    if (in.size() < 44 || in.substr(0, 4) != "RIFF" || in.substr(8, 4) != "WAVE") return bad("This is not a WAV recording.");
    bool have_fmt = false;
    std::size_t pos = 12;
    while (pos + 8 <= in.size()) {
        const std::string_view id = in.substr(pos, 4);
        const std::size_t len = le32(in, pos + 4);
        const std::size_t body = pos + 8;
        if (len > in.size() - body) return bad("The WAV recording is cut off.");
        if (id == "fmt ") {
            if (len < 16) return bad("The WAV recording is damaged.");
            const auto format = le16(in, body);
            const auto channels = le16(in, body + 2);
            const auto rate = le32(in, body + 4);
            const auto bits = le16(in, body + 14);
            if (format != 1 || bits != 16) return bad("The recording must be 16-bit PCM WAV.");
            if (channels != 1) return bad("The recording must be mono.");
            if (rate != static_cast<std::uint32_t>(kSpeechSampleRate)) return bad("The recording must be 16000 Hz.");
            have_fmt = true;
        } else if (id == "data") {
            if (!have_fmt) return bad("The WAV recording is damaged.");
            const std::size_t count = len / 2;
            if (count == 0) return bad("The recording is empty.");
            if (static_cast<double>(count) / kSpeechSampleRate > max_seconds) return bad("The recording is too long.");
            AudioClip clip;
            clip.sample_rate = kSpeechSampleRate;
            clip.samples.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto v = static_cast<std::int16_t>(le16(in, body + i * 2));
                clip.samples.push_back(static_cast<float>(v) / 32768.0F);
            }
            return clip;
        }
        pos = body + len + (len & 1U);  // chunks are padded to an even length
    }
    return bad("The WAV recording has no audio.");
}

}  // namespace podclass::audio
