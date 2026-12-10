#include "api/voice_routes.hpp"

#include <utility>

#include "domain/voice.hpp"

namespace podclass::api {

void register_voice_routes(Router& router, std::function<bool(const std::string&)> speaks,
                           std::shared_ptr<services::VoicePreviewService> previews) {
    router.add(Route{Method::Get, "/api/v1/voices/{id}/preview", [previews](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (VoiceLibrary::find(id) == nullptr) {  // unknown ids never reach the engine
                             return error_response(404, "not_found", "no such voice", false, request.request_id);
                         }
                         if (!previews) {
                             return error_response(502, "provider_unavailable",
                                                   "no speech model is installed on this server", true,
                                                   request.request_id);
                         }
                         auto result = previews->preview(id, request.server_stop);
                         if (!result) {
                             return error_response(result.error(), request.request_id);
                         }
                         auto response = json_response(
                             200, {{"voice", id},
                                   {"audio_url", "/api/v1/audio/" + result->audio_hash + ".wav"},
                                   {"duration_ms", result->duration_ms}});
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     }});

    router.add(Route{Method::Get, "/api/v1/voices", [speaks = std::move(speaks)](const ApiRequest&) {
                         nlohmann::json voices = nlohmann::json::array();
                         for (const auto& v : VoiceLibrary::all()) {
                             voices.push_back({{"id", v.id},
                                               {"name", v.name},
                                               {"language", v.language},
                                               {"description", v.description},
                                               {"default_speed", v.default_speed},
                                               {"engine", v.engine},
                                               {"available", speaks(std::string(v.language))}});
                         }
                         nlohmann::json defaults = nlohmann::json::object();
                         for (const std::string lang : {"en", "hi"}) {
                             if (const auto* d = VoiceLibrary::default_for(lang)) defaults[lang] = d->id;
                         }
                         auto response = json_response(200, {{"voices", voices}, {"default_voice", defaults}});
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     }});
}

}  // namespace podclass::api
