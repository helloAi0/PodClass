#include "storage/audio_store.hpp"

#include <fstream>
#include <system_error>

#include "util/ids.hpp"
#include "util/sha256.hpp"

namespace podclass::storage {

AudioStore::AudioStore(std::filesystem::path root) : root_(std::move(root)) {}

bool AudioStore::is_valid_hash(std::string_view hash) noexcept {
    if (hash.size() != 64) {
        return false;
    }
    for (const char c : hash) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

bool AudioStore::is_valid_extension(std::string_view extension) noexcept {
    if (extension.size() < 2 || extension.size() > 9 || extension.front() != '.') {
        return false;
    }
    for (const char c : extension.substr(1)) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
            return false;
        }
    }
    return true;
}

std::filesystem::path AudioStore::location(std::string_view hash,
                                           std::string_view extension) const {
    return root_ / std::string(hash.substr(0, 2)) / (std::string(hash) + std::string(extension));
}

Result<StoredAudio> AudioStore::put(std::span<const std::uint8_t> bytes,
                                    std::string_view extension) {
    if (bytes.empty()) {
        return Error{ErrorCode::InvalidArgument, "cannot store empty audio"};
    }
    if (!is_valid_extension(extension)) {
        return Error{ErrorCode::InvalidArgument, "bad audio file extension"};
    }
    StoredAudio info;
    info.hash = util::sha256_hex(bytes);
    info.extension = std::string(extension);
    info.size_bytes = bytes.size();

    const auto target = location(info.hash, extension);
    std::error_code ec;
    if (std::filesystem::is_regular_file(target, ec) &&
        std::filesystem::file_size(target, ec) == bytes.size()) {
        return info;  // identical content is already there
    }
    std::filesystem::create_directories(target.parent_path(), ec);
    if (ec) {
        return Error{ErrorCode::Internal, "cannot create the audio folder"};
    }
    // Unique temp name so two threads storing the same audio never share a file.
    auto temp = target;
    temp += ".tmp" + util::random_hex(8);
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) {
            return Error{ErrorCode::Internal, "cannot write the audio file"};
        }
        file.write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        file.flush();
        if (!file) {
            std::filesystem::remove(temp, ec);
            return Error{ErrorCode::Internal, "writing the audio file failed (disk full?)"};
        }
    }
    std::filesystem::rename(temp, target, ec);  // atomic; replaces an identical file if it raced
    if (ec) {
        std::error_code ignore;
        std::filesystem::remove(temp, ignore);
        return Error{ErrorCode::Internal, "cannot finish the audio file"};
    }
    info.newly_written = true;
    return info;
}

Result<std::filesystem::path> AudioStore::path_for(std::string_view hash,
                                                   std::string_view extension) const {
    if (!is_valid_hash(hash) || !is_valid_extension(extension)) {
        return Error{ErrorCode::InvalidArgument, "malformed audio name"};
    }
    auto path = location(hash, extension);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Error{ErrorCode::NotFound, "no such audio"};
    }
    return path;
}

Result<bool> AudioStore::remove(std::string_view hash, std::string_view extension) {
    if (!is_valid_hash(hash) || !is_valid_extension(extension)) {
        return Error{ErrorCode::InvalidArgument, "malformed audio name"};
    }
    std::error_code ec;
    const bool removed = std::filesystem::remove(location(hash, extension), ec);
    if (ec) {
        return Error{ErrorCode::Internal, "cannot delete the audio file"};
    }
    return removed;
}

}  // namespace podclass::storage
