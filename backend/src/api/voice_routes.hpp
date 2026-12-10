// voice_routes.hpp - GET /api/v1/voices: the voice library, for the settings screen.
//
// -> {"voices":[{"id","name","language","description","default_speed","engine","available"}],
//     "default_voice":{"en":"en-maya","hi":"hi-asha"}}
// `available` is false when the installed speech model cannot speak that voice's language, so the
// app can grey it out instead of failing later. Speaker numbers and licence keys are not exposed.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "api/router.hpp"
#include "services/voice_preview.hpp"

namespace podclass::api {

// GET /api/v1/voices/{id}/preview -> {"voice","audio_url","duration_ms"}: the voice says one fixed
// sentence (404 unknown voice, 502 if this server cannot speak that language). Cached.
//
// `speaks(language)` tells whether the running server can really speak "en" / "hi" (engine loaded).
// `previews` may be null (no speech model): the preview route then answers 502.
void register_voice_routes(Router& router, std::function<bool(const std::string&)> speaks,
                           std::shared_ptr<services::VoicePreviewService> previews = nullptr);

}  // namespace podclass::api
