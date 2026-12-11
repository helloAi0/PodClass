// ocr_routes.hpp - POST /api/v1/images/{id}/ocr : read the text in a stored photo.
//
// body (optional): {"language":"en"|"hi"|"hinglish"}  - only a hint for the reader
// -> 200 {"image":"img_...","engine":"gemini:...","needs_review_count":N,
//         "blocks":[{"kind","text","confidence","needs_review","box"?}]}
// 404 unknown image, 502/503 no vision-capable model or the provider failed. The text is a SUGGESTION:
// the student confirms or edits it before anything is taught (Task 4).
#pragma once

#include <memory>

#include "api/router.hpp"
#include "providers/ocr_engine.hpp"
#include "storage/image_store.hpp"

namespace podclass::api {

// `ocr` may be null (no vision model): the route then answers 503.
void register_ocr_routes(Router& router, std::shared_ptr<storage::ImageStore> store,
                         std::shared_ptr<providers::IOCREngine> ocr);

}  // namespace podclass::api
