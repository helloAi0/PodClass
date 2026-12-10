// voice_routes.hpp - GET /api/v1/voices: the voice library, for the settings screen.
//
// -> {"voices":[{"id","name","language","description","default_speed","engine","available"}],
//     "default_voice":{"en":"en-maya","hi":"hi-asha"}}
// `available` is false when the installed speech model cannot speak that voice's language, so the
// app can grey it out instead of failing later. Speaker numbers and licence keys are not exposed.
#pragma once

#include <functional>
#include <string>

#include "api/router.hpp"

namespace podclass::api {

// `speaks(language)` tells whether the running server can really speak "en" / "hi" (engine loaded).
void register_voice_routes(Router& router, std::function<bool(const std::string&)> speaks);

}  // namespace podclass::api
