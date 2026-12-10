#include "api/voice_routes.hpp"

#include <utility>

#include "domain/voice.hpp"

namespace podclass::api {

void register_voice_routes(Router& router, std::function<bool(const std::string&)> speaks) {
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
