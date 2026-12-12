#include "audio/episode.hpp"

#include <cstddef>
#include <string>

namespace podclass::audio {
namespace {

Error bad(std::string message) { return Error{ErrorCode::InvalidArgument, std::move(message)}; }

std::uint32_t le16(std::span<const std::uint8_t> s, std::size_t i) {
    return static_cast<std::uint32_t>(s[i]) | (static_cast<std::uint32_t>(s[i + 1]) << 8);
}
std::uint32_t le32(std::span<const std::uint8_t> s, std::size_t i) { return le16(s, i) | (le16(s, i + 2) << 16); }

bool tag_is(std::span<const std::uint8_t> s, std::size_t at, const char (&tag)[5]) {
    for (std::size_t i = 0; i < 4; ++i) {
        if (s[at + i] != static_cast<std::uint8_t>(tag[i])) return false;
    }
    return true;
}

void put_u16(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
}
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    put_u16(out, v & 0xFFFFU);
    put_u16(out, v >> 16);
}
void put_tag(std::vector<std::uint8_t>& out, const char (&tag)[5]) {
    for (std::size_t i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(tag[i]));
}

}  // namespace

Result<Pcm16> parse_pcm16_wav(std::span<const std::uint8_t> in) {
    if (in.size() < 44 || !tag_is(in, 0, "RIFF") || !tag_is(in, 8, "WAVE")) return bad("not a WAV file");
    Pcm16 out;
    bool have_fmt = false;
    std::size_t pos = 12;
    while (pos + 8 <= in.size()) {
        const std::size_t len = le32(in, pos + 4);
        const std::size_t body = pos + 8;
        if (len > in.size() - body) return bad("the WAV file is cut off");
        if (tag_is(in, pos, "fmt ")) {
            if (len < 16) return bad("the WAV file is damaged");
            if (le16(in, body) != 1U || le16(in, body + 14) != 16U) return bad("the WAV file must be 16-bit PCM");
            if (le16(in, body + 2) != 1U) return bad("the WAV file must be mono");
            out.sample_rate = static_cast<int>(le32(in, body + 4));
            if (out.sample_rate < 8000 || out.sample_rate > 48000) return bad("unsupported sample rate");
            have_fmt = true;
        } else if (tag_is(in, pos, "data")) {
            if (!have_fmt) return bad("the WAV file is damaged");
            const std::size_t count = len / 2;
            out.samples.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                out.samples.push_back(static_cast<std::int16_t>(le16(in, body + i * 2)));
            }
            if (out.samples.empty()) return bad("the WAV file has no audio");
            return out;
        }
        pos = body + len + (len & 1U);
    }
    return bad("the WAV file has no audio");
}

Result<std::vector<std::uint8_t>> encode_pcm16_wav(const Pcm16& pcm) {
    if (pcm.samples.empty() || pcm.sample_rate <= 0) return bad("nothing to write");
    const std::size_t data_bytes = pcm.samples.size() * 2;
    if (data_bytes > 0xFFFFFFFFULL - 36) return bad("audio is too long for one WAV file");
    const auto rate = static_cast<std::uint32_t>(pcm.sample_rate);
    const auto size = static_cast<std::uint32_t>(data_bytes);
    std::vector<std::uint8_t> out;
    out.reserve(44 + data_bytes);
    put_tag(out, "RIFF");
    put_u32(out, 36U + size);
    put_tag(out, "WAVE");
    put_tag(out, "fmt ");
    put_u32(out, 16U);
    put_u16(out, 1U);
    put_u16(out, 1U);
    put_u32(out, rate);
    put_u32(out, rate * 2U);
    put_u16(out, 2U);
    put_u16(out, 16U);
    put_tag(out, "data");
    put_u32(out, size);
    for (const auto s : pcm.samples) put_u16(out, static_cast<std::uint16_t>(s));
    return out;
}

Result<void> EpisodeBuilder::add(const Pcm16& turn) {
    if (turn.samples.empty() || turn.sample_rate <= 0) return bad("a turn has no audio");
    if (episode_.sample_rate != 0 && episode_.sample_rate != turn.sample_rate) {
        return bad("the turns were voiced at different sample rates");
    }
    const bool first = episode_.samples.empty();
    const std::size_t pause = first ? 0 : static_cast<std::size_t>(turn.sample_rate) * static_cast<std::size_t>(pause_ms_) / 1000;
    const double seconds = static_cast<double>(episode_.samples.size() + pause + turn.samples.size()) / turn.sample_rate;
    if (seconds > kMaxEpisodeSeconds) return bad("the episode would be longer than 40 minutes");
    episode_.sample_rate = turn.sample_rate;
    episode_.samples.insert(episode_.samples.end(), pause, std::int16_t{0});
    episode_.samples.insert(episode_.samples.end(), turn.samples.begin(), turn.samples.end());
    return ok();
}

double EpisodeBuilder::duration_seconds() const noexcept {
    return episode_.sample_rate > 0 ? static_cast<double>(episode_.samples.size()) / episode_.sample_rate : 0.0;
}

Result<std::vector<std::uint8_t>> EpisodeBuilder::finish() const { return encode_pcm16_wav(episode_); }

}  // namespace podclass::audio
