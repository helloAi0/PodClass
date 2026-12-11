#include "api/ocr_routes.hpp"

#include <utility>

#include "util/ids.hpp"

namespace podclass::api {

void register_ocr_routes(Router& router, std::shared_ptr<storage::ImageStore> store,
                         std::shared_ptr<providers::IOCREngine> ocr) {
    router.add(Route{Method::Post, "/api/v1/images/{id}/ocr", [store, ocr](const ApiRequest& request) {
                         const std::string& id = request.path_params.at("id");
                         std::string language;
                         if (!request.body.empty()) {
                             const auto body = nlohmann::json::parse(request.body, nullptr, false);
                             if (body.is_discarded() || !body.is_object()) {
                                 return error_response(400, "invalid_argument", "the body must be a JSON object", false, request.request_id);
                             }
                             if (body.contains("language")) {
                                 if (!body["language"].is_string()) {
                                     return error_response(400, "invalid_argument", "language must be a string", false, request.request_id);
                                 }
                                 language = body["language"].get<std::string>();
                                 if (language != "en" && language != "hi" && language != "hinglish") {
                                     return error_response(400, "invalid_argument", "language must be en, hi or hinglish", false, request.request_id);
                                 }
                             }
                         }
                         if (!util::is_image_id(id)) return error_response(404, "not_found", "no such image", false, request.request_id);
                         auto image = store->get(id);
                         if (!image) return error_response(image.error(), request.request_id);
                         if (!ocr) {
                             return error_response(503, "provider_unavailable", "no model that can read photos is configured on this server", false,
                                                   request.request_id);
                         }
                         // Re-read orientation is not possible (metadata was removed); the client sends it back if it knows it.
                         providers::OcrRequest call;
                         call.image_bytes = std::move(image->bytes);
                         call.format = image->format;
                         call.language_hint = language;
                         if (request.query.count("orientation") != 0) {
                             const auto& o = request.query.at("orientation");
                             if (o.size() == 1 && o[0] >= '1' && o[0] <= '8') call.exif_orientation = o[0] - '0';
                         }
                         auto result = ocr->recognize(call, request.server_stop);
                         if (!result) return error_response(result.error(), request.request_id);
                         nlohmann::json blocks = nlohmann::json::array();
                         int review = 0;
                         for (const auto& b : result->blocks) {
                             nlohmann::json j = {{"kind", providers::to_string(b.kind)},
                                                 {"text", b.text},
                                                 {"confidence", b.confidence},
                                                 {"needs_review", b.needs_review}};
                             if (b.box) j["box"] = {{"x", b.box->x}, {"y", b.box->y}, {"width", b.box->width}, {"height", b.box->height}};
                             review += b.needs_review ? 1 : 0;
                             blocks.push_back(std::move(j));
                         }
                         auto response = json_response(200, {{"image", id},
                                                             {"engine", result->engine},
                                                             {"needs_review_count", review},
                                                             {"blocks", blocks}});
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     }});
}

}  // namespace podclass::api
