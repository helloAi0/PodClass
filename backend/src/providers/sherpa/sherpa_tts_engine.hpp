// sherpa_tts_engine.hpp - ITTSEngine backed by sherpa-onnx (Kokoro-82M, offline).
// Compiled only when CMake is given -DPODCLASS_WITH_SHERPA=ON and
// -DSHERPA_ONNX_ROOT=<prebuilt folder> (see docs/learning/phase-2-task-5.md).
// Only sherpa_tts_engine.cpp includes the sherpa-onnx C header.
#pragma once

#include <filesystem>
#include <memory>

#include "providers/tts_engine.hpp"

namespace podclass::providers {

struct SherpaTtsConfig {
    std::filesystem::path model_dir;  // contains model.onnx, voices.bin, tokens.txt
    std::filesystem::path
        lexicon;  // e.g. lexicon-en-us.txt (empty = <model_dir>/lexicon-en-us.txt if present)
    int num_threads = 2;
};

// Checks that the model files exist, then loads the model (takes ~1 s and
// ~hundreds of MB of RAM). Errors name the missing file, never anything secret.
[[nodiscard]] Result<std::unique_ptr<ITTSEngine>> make_sherpa_tts_engine(
    const SherpaTtsConfig& config);

}  // namespace podclass::providers
