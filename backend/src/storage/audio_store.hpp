// audio_store.hpp - audio files named by the SHA-256 of their bytes.
//
//   <root>/ab/abcdef...(64 hex).wav
//
// Why content hashes: identical audio is stored once (the same sentence voiced
// twice costs no extra disk), a URL never changes meaning so it can be cached
// "forever", and a file name can never contain "../" because only 64 hex
// digits are accepted.
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "domain/result.hpp"

namespace podclass::storage {

struct StoredAudio {
    std::string hash;       // 64 lowercase hex
    std::string extension;  // e.g. ".wav"
    std::uintmax_t size_bytes = 0;
    bool newly_written = false;  // false when identical content already existed
};

class AudioStore {
public:
    explicit AudioStore(std::filesystem::path root);

    // Stores `bytes`; `extension` is ".wav", ".opus", ... (1-8 chars of [a-z0-9] after the dot).
    [[nodiscard]] Result<StoredAudio> put(std::span<const std::uint8_t> bytes,
                                          std::string_view extension);

    // Path of a stored file; NotFound if absent, InvalidArgument for a malformed hash/extension.
    [[nodiscard]] Result<std::filesystem::path> path_for(std::string_view hash,
                                                         std::string_view extension) const;

    // Deletes a stored file. true = removed, false = it was not there. InvalidArgument for a malformed name.
    [[nodiscard]] Result<bool> remove(std::string_view hash, std::string_view extension);

    [[nodiscard]] static bool is_valid_hash(std::string_view hash) noexcept;
    [[nodiscard]] static bool is_valid_extension(std::string_view extension) noexcept;

private:
    [[nodiscard]] std::filesystem::path location(std::string_view hash,
                                                 std::string_view extension) const;
    std::filesystem::path root_;
};

}  // namespace podclass::storage
