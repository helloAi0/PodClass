#include "api/image_routes.hpp"

#include <utility>

namespace podclass::api {
namespace {

std::string media_of(const ApiRequest& r) {
    auto v = r.header("content-type");
    const auto semi = v.find(';');
    if (semi != std::string::npos) v.resize(semi);
    while (!v.empty() && v.back() == ' ') v.pop_back();
    for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v;
}

}  // namespace

void register_image_routes(Router& router, std::shared_ptr<storage::ImageStore> store, services::ImageLimits limits) {
    router.add(Route{Method::Post, "/api/v1/images",
                     [store, limits](const ApiRequest& request) {
                         auto clean = services::sanitize_image(request.body, limits);
                         if (!clean) return error_response(clean.error(), request.request_id);
                         if (media_of(request) != services::mime_type(clean->format)) {
                             return error_response(400, "invalid_argument",
                                                   "the Content-Type does not match the image that was sent", false,
                                                   request.request_id);
                         }
                         auto id = store->put(*clean);
                         if (!id) return error_response(id.error(), request.request_id);
                         const std::string self = "/api/v1/images/" + *id;
                         auto response = json_response(
                             201, {{"id", *id},
                                   {"format", clean->format == services::ImageFormat::Jpeg ? "jpeg" : "png"},
                                   {"width", clean->width},
                                   {"height", clean->height},
                                   {"bytes", clean->bytes.size()},
                                   {"exif_orientation", clean->exif_orientation},
                                   {"removed_bytes", clean->removed_bytes},
                                   {"links", {{"self", self}}}});
                         response.headers.emplace_back("Location", self);
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     },
                     {"image/jpeg", "image/png"}, limits.max_bytes});

    router.add(Route{Method::Get, "/api/v1/images/{id}", [store](const ApiRequest& request) {
                         auto image = store->get(request.path_params.at("id"));
                         if (!image) {
                             return image.error().code == ErrorCode::InvalidArgument
                                        ? error_response(404, "not_found", "no such image", false, request.request_id)
                                        : error_response(image.error(), request.request_id);
                         }
                         ApiResponse response;
                         response.content_type = std::string(services::mime_type(image->format));
                         response.body = std::move(image->bytes);
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     }});

    router.add(Route{Method::Delete, "/api/v1/images/{id}", [store](const ApiRequest& request) {
                         auto done = store->remove(request.path_params.at("id"));
                         if (!done) {
                             return done.error().code == ErrorCode::InvalidArgument
                                        ? error_response(404, "not_found", "no such image", false, request.request_id)
                                        : error_response(done.error(), request.request_id);
                         }
                         ApiResponse response;
                         response.status = 204;
                         return response;
                     }});
}

}  // namespace podclass::api
