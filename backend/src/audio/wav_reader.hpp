// wav_reader.hpp - read the one WAV shape the browser sends for speech: 16 kHz, mono, 16-bit PCM.
//
// Strict on purpose: the upload is untrusted, and the recorder in the web app produces exactly this format,
// so anything else is refused with a message instead of being converted by guesswork. Chunk sizes are checked
// against the file length; extra chunks (LIST, etc.) are skipped.
#pragma once

#include <cstddef>
#include <string_view>

#include "audio/audio_clip.hpp"
#include "domain/result.hpp"

namespace podclass::audio {

inline constexpr int kSpeechSampleRate = 16000;
inline constexpr double kMaxSpeechSeconds = 60.0;

[[nodiscard]] Result<AudioClip> decode_speech_wav(std::string_view bytes, double max_seconds = kMaxSpeechSeconds);

}  // namespace podclass::audio
