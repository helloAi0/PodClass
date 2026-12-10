// image_routes.hpp - photo upload for "photo to notes" (Module E).
//
//   POST   /api/v1/images       body = the raw image, Content-Type image/jpeg or image/png (not multipart)
//       -> 201 {"id","format","width","height","bytes","exif_orientation","removed_bytes","links":{"self"}}
//       400 not a JPEG/PNG, damaged, too small/large; 413 over 8 MiB; 415 other media type; 429 store full
//   GET    /api/v1/images/{id}  the cleaned photo (so the review screen can show it); Cache-Control: no-store
//   DELETE /api/v1/images/{id}  204 (also when it is already gone)
//
// The type is decided from the bytes; the Content-Type header only has to agree with them.
#pragma once

#include <memory>

#include "api/router.hpp"
#include "services/image_sanitizer.hpp"
#include "storage/image_store.hpp"

namespace podclass::api {

void register_image_routes(Router& router, std::shared_ptr<storage::ImageStore> store,
                           services::ImageLimits limits = {});

}  // namespace podclass::api
