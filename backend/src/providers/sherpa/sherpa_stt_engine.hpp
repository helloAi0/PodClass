// sherpa_stt_engine.hpp - ISTTEngine backed by sherpa-onnx running a Whisper model on the CPU (offline, private).
// Compiled only with -DPODCLASS_WITH_SHERPA=ON, like the speech engine. Only the .cpp includes the C header.
#pragma once

#include <filesystem>
#include <memory>

#include "providers/stt_engine.hpp"

namespace podclass::providers {

struct SherpaSttConfig {
    // Folder of an unpacked sherpa-onnx Whisper model: <name>-encoder[.int8].onnx, <name>-decoder[.int8].onnx,
    // <name>-tokens.txt (e.g. sherpa-onnx-whisper-tiny.en).
    std::filesystem::path model_dir;
    int num_threads = 2;
};

// A folder name or file name ending in ".en" means an English-only model (it cannot do Hindi).
[[nodiscard]] Result<std::unique_ptr<ISTTEngine>> make_sherpa_stt_engine(const SherpaSttConfig& config);

}  // namespace podclass::providers
