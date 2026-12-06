// wav_writer.hpp - encode an AudioClip as a 16-bit PCM mono WAV file.
// WAV is the simplest lossless container, so it is the Phase 2 spike format.
// Phase 3 (Gate G6) decides the format sent to browsers (Opus/MP3/AAC).
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "audio/audio_clip.hpp"
#include "domain/result.hpp"

namespace podclass::audio {

// 44-byte RIFF header + little-endian int16 samples. Out-of-range samples are
// clamped, NaN becomes silence. Fails (InvalidArgument) for an empty clip, a
// non-positive sample rate, or a clip too large for the 4 GiB RIFF limit.
[[nodiscard]] Result<std::vector<std::uint8_t>> encode_wav_pcm16(const AudioClip& clip);

// Encodes and writes to `path` (parent folders are created). Writes to a
// temporary sibling file first and renames, so a crash never leaves a
// half-written .wav that looks complete.
[[nodiscard]] Result<void> write_wav_file(const std::filesystem::path& path, const AudioClip& clip);

}  // namespace podclass::audio
