#include "audio/wav_writer.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <system_error>

namespace podclass::audio {
namespace {

constexpr std::size_t kHeaderSize = 44;
constexpr std::uint16_t kChannels = 1;
constexpr std::uint16_t kBitsPerSample = 16;

// Explicit little-endian writers: correct on any host byte order.
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
}
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int shift = 0; shift < 32; shift += 8) {
        out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFFU));
    }
}
void put_tag(std::vector<std::uint8_t>& out, const char (&tag)[5]) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(tag[i]));
    }
}

std::int16_t to_pcm16(float sample) noexcept {
    if (std::isnan(sample)) {
        return 0;
    }
    const float clamped = std::clamp(sample, -1.0F, 1.0F);
    return static_cast<std::int16_t>(std::lrintf(clamped * 32767.0F));
}

}  // namespace

Result<std::vector<std::uint8_t>> encode_wav_pcm16(const AudioClip& clip) {
    if (clip.samples.empty()) {
        return Error{ErrorCode::InvalidArgument, "cannot write a WAV file with no audio"};
    }
    if (clip.sample_rate <= 0) {
        return Error{ErrorCode::InvalidArgument, "sample rate must be positive"};
    }
    constexpr std::size_t kMaxData = std::numeric_limits<std::uint32_t>::max() - 36;
    const std::size_t data_bytes = clip.samples.size() * 2;
    if (data_bytes > kMaxData) {
        return Error{ErrorCode::InvalidArgument, "audio is too long for a single WAV file"};
    }
    const auto rate = static_cast<std::uint32_t>(clip.sample_rate);
    const auto data_size = static_cast<std::uint32_t>(data_bytes);

    std::vector<std::uint8_t> out;
    out.reserve(kHeaderSize + data_bytes);
    put_tag(out, "RIFF");
    put_u32(out, 36U + data_size);  // file size minus the first 8 bytes
    put_tag(out, "WAVE");
    put_tag(out, "fmt ");
    put_u32(out, 16U);                                                            // fmt chunk size
    put_u16(out, 1U);                                                             // 1 = integer PCM
    put_u16(out, kChannels);                                                      //
    put_u32(out, rate);                                                           //
    put_u32(out, rate * kChannels * (kBitsPerSample / 8U));                       // byte rate
    put_u16(out, static_cast<std::uint16_t>(kChannels * (kBitsPerSample / 8U)));  // block align
    put_u16(out, kBitsPerSample);                                                 //
    put_tag(out, "data");
    put_u32(out, data_size);
    for (const float s : clip.samples) {
        put_u16(out, static_cast<std::uint16_t>(to_pcm16(s)));
    }
    return out;
}

Result<void> write_wav_file(const std::filesystem::path& path, const AudioClip& clip) {
    auto bytes = encode_wav_pcm16(clip);
    if (!bytes) {
        return bytes.error();
    }
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return Error{ErrorCode::Internal,
                         "cannot create folder " + path.parent_path().string()};
        }
    }
    auto temp = path;
    temp += ".part";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) {
            return Error{ErrorCode::Internal, "cannot write " + temp.string()};
        }
        file.write(reinterpret_cast<const char*>(bytes->data()),
                   static_cast<std::streamsize>(bytes->size()));
        file.flush();
        if (!file) {
            return Error{ErrorCode::Internal, "write failed for " + temp.string()};
        }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return Error{ErrorCode::Internal, "cannot finish " + path.string()};
    }
    return ok();
}

}  // namespace podclass::audio
