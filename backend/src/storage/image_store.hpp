// image_store.hpp - cleaned photo uploads, stored under random names.
//
//   <root>/img_<16 random hex>.jpg | .png
//
// Section 5 of SECURITY_AND_PRIVACY.md: the file name is chosen by the server (never by the client), the folder
// is outside any web root, and only bytes that already passed sanitize_image() are stored. Photos are
// temporary: the app deletes one once the student has confirmed the text (DELETE /api/v1/images/{id}).
#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

#include "domain/result.hpp"
#include "services/image_sanitizer.hpp"

namespace podclass::storage {

struct ImageStoreLimits {
    std::size_t max_files = 200;
    std::uintmax_t max_total_bytes = 256ULL * 1024 * 1024;
};

struct StoredImage {
    services::ImageFormat format = services::ImageFormat::Jpeg;
    std::string bytes;
};

class ImageStore {
public:
    explicit ImageStore(std::filesystem::path root, ImageStoreLimits limits = {});

    // Writes the bytes under a new random id. RateLimited (429) when the store is full: delete old photos first.
    [[nodiscard]] Result<std::string> put(const services::CleanImage& image);
    // InvalidArgument for a malformed id, NotFound when absent.
    [[nodiscard]] Result<StoredImage> get(std::string_view id) const;
    // Deleting a missing id is not an error (the goal "it is gone" holds).
    [[nodiscard]] Result<void> remove(std::string_view id);

private:
    [[nodiscard]] std::filesystem::path path_of(std::string_view id, services::ImageFormat format) const;

    std::filesystem::path root_;
    ImageStoreLimits limits_;
    mutable std::mutex mutex_;  // serialises put/remove so the capacity check cannot be raced
};

}  // namespace podclass::storage
