#include "storage/image_store.hpp"

#include <fstream>
#include <system_error>

#include "util/ids.hpp"

namespace podclass::storage {
namespace {

const char* extension(services::ImageFormat f) { return f == services::ImageFormat::Jpeg ? ".jpg" : ".png"; }

}  // namespace

ImageStore::ImageStore(std::filesystem::path root, ImageStoreLimits limits) : root_(std::move(root)), limits_(limits) {}

std::filesystem::path ImageStore::path_of(std::string_view id, services::ImageFormat format) const {
    return root_ / (std::string(id) + extension(format));
}

Result<std::string> ImageStore::put(const services::CleanImage& image) {
    if (image.bytes.empty()) return Error{ErrorCode::InvalidArgument, "cannot store an empty image"};
    const std::lock_guard lock(mutex_);
    std::error_code ec;
    std::filesystem::create_directories(root_, ec);
    if (ec) return Error{ErrorCode::Internal, "cannot create the photo folder"};

    std::size_t files = 0;
    std::uintmax_t total = 0;
    for (const auto& entry : std::filesystem::directory_iterator(root_, ec)) {
        std::error_code e2;
        if (entry.is_regular_file(e2)) {
            ++files;
            total += entry.file_size(e2);
        }
    }
    if (files >= limits_.max_files || total + image.bytes.size() > limits_.max_total_bytes) {
        return Error{ErrorCode::RateLimited, "too many stored photos; delete some and try again"};
    }

    const std::string id = util::new_image_id();
    const auto target = path_of(id, image.format);
    auto temp = target;
    temp += ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) return Error{ErrorCode::Internal, "cannot write the photo"};
        file.write(image.bytes.data(), static_cast<std::streamsize>(image.bytes.size()));
        file.flush();
        if (!file) {
            std::filesystem::remove(temp, ec);
            return Error{ErrorCode::Internal, "writing the photo failed (disk full?)"};
        }
    }
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::error_code ignore;
        std::filesystem::remove(temp, ignore);
        return Error{ErrorCode::Internal, "cannot finish the photo"};
    }
    return id;
}

Result<StoredImage> ImageStore::get(std::string_view id) const {
    if (!util::is_image_id(id)) return Error{ErrorCode::InvalidArgument, "malformed image id"};
    for (const auto format : {services::ImageFormat::Jpeg, services::ImageFormat::Png}) {
        const auto path = path_of(id, format);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) continue;
        std::ifstream file(path, std::ios::binary);
        if (!file) continue;
        StoredImage out;
        out.format = format;
        out.bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        return out;
    }
    return Error{ErrorCode::NotFound, "no such image"};
}

Result<void> ImageStore::remove(std::string_view id) {
    if (!util::is_image_id(id)) return Error{ErrorCode::InvalidArgument, "malformed image id"};
    const std::lock_guard lock(mutex_);
    for (const auto format : {services::ImageFormat::Jpeg, services::ImageFormat::Png}) {
        std::error_code ec;
        std::filesystem::remove(path_of(id, format), ec);
        if (ec) return Error{ErrorCode::Internal, "cannot delete the photo"};
    }
    return {};
}

}  // namespace podclass::storage
