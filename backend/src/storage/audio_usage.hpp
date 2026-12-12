// audio_usage.hpp - "is any stored row still pointing at this audio file?"
//
// Audio files are named by the hash of their bytes and shared: the same sentence voiced for two lessons is ONE
// file. So deleting a lesson may only delete a file when nothing else uses it.
#pragma once

#include <string>

#include "domain/result.hpp"

namespace podclass::storage {

class IAudioUsage {
public:
    virtual ~IAudioUsage() = default;
    // True when a lesson segment, a tutor answer, a podcast turn or a podcast episode names this hash.
    virtual Result<bool> audio_in_use(const std::string& hash) = 0;

protected:
    IAudioUsage() = default;
    IAudioUsage(const IAudioUsage&) = default;
    IAudioUsage& operator=(const IAudioUsage&) = default;
};

}  // namespace podclass::storage
