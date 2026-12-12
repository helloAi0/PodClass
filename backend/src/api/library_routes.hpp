// library_routes.hpp - deleting saved items.
//
//   DELETE /api/v1/lessons/{id}   -> 200 {"deleted":"lsn_...","audio_files_removed":n,"audio_files_kept":m}
//   DELETE /api/v1/podcasts/{id}  -> same shape
// 404 unknown/malformed id; 409 while the item is still being made or voiced (cancel it first).
// Audio files are removed only when no other lesson or podcast uses the same file.
#pragma once

#include <memory>

#include "api/router.hpp"
#include "services/library_service.hpp"

namespace podclass::api {

void register_library_routes(Router& router, std::shared_ptr<services::LibraryService> library);

}  // namespace podclass::api
