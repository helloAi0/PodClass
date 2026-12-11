#include "api/stt_routes.hpp"

#include <algorithm>
#include <utility>

#include "audio/wav_reader.hpp"

namespace podclass::api {
namespace {

// 60 s of 16 kHz 16-bit mono is 1,920,000 bytes; leave room for headers.
constexpr std::size_t kMaxBodyBytes = 2U * 1024 * 1024 + 4096;

}  // namespace

void register_stt_routes(Router& router, std::shared_ptr<providers::ISTTEngine> stt) {
    router.add(Route{Method::Get, "/api/v1/stt", [stt](const ApiRequest&) {
                         nlohmann::json languages = nlohmann::json::array();
                         if (stt) {
                             for (const char* lang : {"en", "hi"}) {
                                 if (stt->can_hear(lang)) languages.push_back(lang);
                             }
                         }
                         auto response = json_response(200, {{"available", stt != nullptr}, {"languages", languages}});
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     }});

    router.add(Route{Method::Post, "/api/v1/stt",
                     [stt](const ApiRequest& request) {
                         std::string language;
                         if (const auto it = request.query.find("language"); it != request.query.end()) {
                             language = it->second;
                             if (language != "en" && language != "hi") {
                                 return error_response(400, "invalid_argument", "language must be en or hi", false, request.request_id);
                             }
                         }
                         auto clip = audio::decode_speech_wav(request.body);
                         if (!clip) return error_response(clip.error(), request.request_id);
                         if (!stt) {
                             return error_response(503, "provider_unavailable", "no speech-to-text model is installed on this server", false,
                                                   request.request_id);
                         }
                         if (!language.empty() && !stt->can_hear(language)) {
                             return error_response(400, "invalid_argument", "this server cannot transcribe that language", false, request.request_id);
                         }
                         const auto duration_ms = static_cast<long long>(clip->duration_seconds() * 1000.0);
                         providers::SttRequest call;
                         call.audio = std::move(*clip);
                         call.language = language;
                         auto result = stt->transcribe(call, request.server_stop);
                         if (!result) return error_response(result.error(), request.request_id);
                         auto response = json_response(200, {{"text", result->text},
                                                             {"language", result->language},
                                                             {"duration_ms", duration_ms},
                                                             {"engine", std::string(stt->name())}});
                         response.headers.emplace_back("Cache-Control", "no-store");
                         return response;
                     },
                     {"audio/wav", "audio/x-wav", "audio/wave"}, kMaxBodyBytes});
}

}  // namespace podclass::api
