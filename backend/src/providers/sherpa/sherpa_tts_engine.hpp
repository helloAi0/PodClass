// sherpa_tts_engine.hpp - ITTSEngine backed by sherpa-onnx (Kokoro-82M, offline).
// Compiled only when CMake is given -DPODCLASS_WITH_SHERPA=ON and
// -DSHERPA_ONNX_ROOT=<prebuilt folder> (see docs/learning/phase-2-task-5.md).
// Only sherpa_tts_engine.cpp includes the sherpa-onnx C header.
#pragma once

#include <filesystem>
#include <memory>

#include "providers/phonemizer.hpp"
#include "providers/tts_engine.hpp"

namespace podclass::providers {

struct SherpaTtsConfig {
    std::filesystem::path model_dir;  // contains model.onnx, voices.bin, tokens.txt
    std::filesystem::path
        lexicon;  // e.g. lexicon-en-us.txt (empty = <model_dir>/lexicon-en-us.txt if present)
    int num_threads = 2;
    // Turns Hindi text into phonemes (espeak-ng). Null = Hindi is not available, English still works.
    std::shared_ptr<IPhonemizer> phonemizer;
};

// The model must be the Kokoro v1.0 multi-language package (54 voices, see ADR 0007); the older
// English-only kokoro-en-v0_19 (11 voices) is refused with a message saying so.
// Checks that the model files exist, then loads the model (takes ~1 s and
// ~hundreds of MB of RAM). Errors name the missing file, never anything secret.
[[nodiscard]] Result<std::unique_ptr<ITTSEngine>> make_sherpa_tts_engine(
    const SherpaTtsConfig& config);

}  // namespace podclass::providers
