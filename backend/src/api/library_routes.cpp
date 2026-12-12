#include "api/library_routes.hpp"

#include "util/ids.hpp"

namespace podclass::api {
namespace {

using nlohmann::json;

ApiResponse report_response(const std::string& id, const services::DeleteReport& report) {
    return json_response(200, {{"deleted", id},
                               {"audio_files_removed", report.files_removed},
                               {"audio_files_kept", report.files_kept}});
}

}  // namespace

void register_library_routes(Router& router, std::shared_ptr<services::LibraryService> library) {
    router.add(Route{Method::Delete, "/api/v1/lessons/{id}", [library](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_lesson_id(id)) {
                             return error_response(404, "not_found", "no such lesson", false, request.request_id);
                         }
                         auto done = library->delete_lesson(id);
                         if (!done) return error_response(done.error(), request.request_id);
                         return report_response(id, *done);
                     }});
    router.add(Route{Method::Delete, "/api/v1/podcasts/{id}", [library](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) {
                             return error_response(404, "not_found", "no such podcast", false, request.request_id);
                         }
                         auto done = library->delete_podcast(id);
                         if (!done) return error_response(done.error(), request.request_id);
                         return report_response(id, *done);
                     }});
}

}  // namespace podclass::api
