// stt_routes.hpp - POST /api/v1/stt : spoken question -> text the student can edit.
//
// body = a WAV file (Content-Type audio/wav): 16 kHz, mono, 16-bit PCM, at most 60 s. The web app records and
// encodes this itself, so the server needs no audio decoder. Optional query ?language=en|hi.
// -> 200 {"text","language","duration_ms","engine"}   (text may be empty: nothing intelligible was said)
// 400 not the expected WAV / too long / bad language; 413 too big; 415 other media type;
// 503 no speech-to-text model configured; 502 the engine failed.
// GET /api/v1/stt -> {"available":bool,"languages":["en",...]} so the app can show or hide the microphone.
// The audio is processed in memory and discarded; it is never written to disk.
#pragma once

#include <memory>

#include "api/router.hpp"
#include "providers/stt_engine.hpp"

namespace podclass::api {

// `stt` may be null (no model): the route then answers 503, so the web app can hide the microphone.
void register_stt_routes(Router& router, std::shared_ptr<providers::ISTTEngine> stt);

}  // namespace podclass::api
