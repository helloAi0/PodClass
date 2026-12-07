// audio_routes.hpp - serves stored audio.
//
//   GET /api/v1/audio/{hash}.wav
//     200 whole file | 206 with "Range: bytes=a-b" | 416 bad range | 304 If-None-Match | 404
//
// The URL contains the SHA-256 of the bytes, so the content can never change:
// responses are cacheable "forever" (immutable) and the hash is the ETag.
#pragma once

#include <memory>

#include "api/router.hpp"
#include "storage/audio_store.hpp"

namespace podclass::api {

void register_audio_routes(Router& router, std::shared_ptr<storage::AudioStore> store);

}  // namespace podclass::api
