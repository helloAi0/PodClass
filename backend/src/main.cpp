// podclass-server - the PodClass HTTP backend.
//
//   podclass_server [--host 127.0.0.1] [--port 8080] [--env-file .env] [--data-dir data]
//
// Endpoints: GET /api/v1/health, POST/GET /api/v1/lessons (Task 3). SSE events,
// cancel and audio arrive in Tasks 4-5. Ctrl+C stops the server cleanly.
#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#include "api/api_gateway.hpp"
#include "api/audio_routes.hpp"
#include "api/core_routes.hpp"
#include "api/lesson_routes.hpp"
#include "api/library_routes.hpp"
#include "api/podcast_routes.hpp"
#include "api/tutor_routes.hpp"
#include "api/image_routes.hpp"
#include "api/ocr_routes.hpp"
#include "api/stt_routes.hpp"
#include "providers/llm_ocr_engine.hpp"
#include "api/voice_routes.hpp"
#include "storage/image_store.hpp"
#include "app/provider_factory.hpp"
#include "config/build_info.hpp"
#include "config/settings.hpp"
#include "services/lesson_service.hpp"
#include "services/library_service.hpp"
#include "services/podcast_service.hpp"
#include "services/tutor_service.hpp"
#include "services/voice_preview.hpp"
#include "storage/audio_store.hpp"
#include "storage/sqlite_lesson_repository.hpp"
#include "transport/http_server.hpp"

namespace {

volatile std::sig_atomic_t g_stop = 0;

extern "C" void on_signal(int /*signal*/) {
    g_stop = 1;
}

}  // namespace

int main(int argc, char** argv) {
    podclass::transport::HttpServerOptions options;
    std::string env_file = ".env";
    std::string data_dir_override;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            options.host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            try {
                options.port = std::stoi(argv[++i]);
            } catch (const std::exception&) {
                options.port = -1;
            }
            if (options.port < 0 || options.port > 65535) {
                std::cerr << "error: --port must be 0..65535\n";
                return 1;
            }
        } else if (arg == "--env-file" && i + 1 < argc) {
            env_file = argv[++i];
        } else if (arg == "--data-dir" && i + 1 < argc) {
            data_dir_override = argv[++i];
        } else {
            std::cerr << "Usage: podclass_server [--host 127.0.0.1] [--port 8080] "
                         "[--env-file .env] [--data-dir data]\n";
            return 1;
        }
    }

    auto dotenv = podclass::config::load_dotenv_file(env_file);
    if (!dotenv) {
        std::cerr << "error: " << dotenv.error().message << '\n';
        return 2;
    }
    auto settings = podclass::config::load_settings(podclass::config::layered(
        podclass::config::process_environment(), std::move(dotenv).value()));
    if (!data_dir_override.empty()) {
        settings.data_dir = data_dir_override;
    }

    const auto chain =
        podclass::app::make_llm_chain(settings, podclass::app::make_http_client(settings));
    if (!chain.provider) {
        std::cerr << "error: no LLM provider is configured. Set GEMINI_API_KEY (free key: "
                     "https://aistudio.google.com/apikey) in backend/.env; see .env.example.\n";
        return 2;
    }

    const std::filesystem::path data_dir = settings.data_dir;
    std::error_code ec;
    std::filesystem::create_directories(data_dir, ec);
    auto repository =
        podclass::storage::SqliteLessonRepository::open({data_dir / "podclass.db", {}});
    if (!repository) {
        std::cerr << "error: " << repository.error().message << '\n';
        return 2;
    }
    std::shared_ptr<podclass::storage::SqliteLessonRepository> sqlite = std::move(repository).value();
    std::shared_ptr<podclass::storage::ILessonRepository> lessons = sqlite;
    std::shared_ptr<podclass::storage::ITutorRepository> tutor_store = sqlite;
    auto audio_store = std::make_shared<podclass::storage::AudioStore>(data_dir / "audio");

    std::shared_ptr<podclass::providers::ITTSEngine> voice;
    if (!settings.tts_model_dir.empty()) {
        auto tts = podclass::app::make_tts(settings);
        if (!tts) {
            std::cerr << "error: " << tts.error().message << '\n';
            return 2;
        }
        voice = std::move(tts).value();
    }
    std::shared_ptr<podclass::providers::ISTTEngine> listener;
    if (!settings.stt_model_dir.empty()) {
        auto stt = podclass::app::make_stt(settings);
        if (!stt) {
            std::cerr << "error: " << stt.error().message << '\n';
            return 2;
        }
        listener = std::move(stt).value();
        std::cout << "Listening: speech-to-text on (" << listener->name() << (listener->can_hear("hi") ? ", English and Hindi" : ", English only") << ").\n";
    }
    auto hub = std::make_shared<podclass::services::EventHub>();
    auto service = std::make_shared<podclass::services::LessonService>(
        lessons, audio_store, chain.provider, voice, podclass::services::LessonServiceOptions{},
        hub);
    if (const auto recovered = service->recover(); recovered && *recovered > 0) {
        std::cout << "Marked " << *recovered
                  << " unfinished lesson(s) from the last run as failed.\n";
    }

    auto tutor = std::make_shared<podclass::services::TutorService>(lessons, tutor_store, audio_store,
                                                                    chain.provider, voice);
    if (const auto repaired = tutor->recover(); repaired && *repaired > 0) {
        std::cout << "Repaired " << *repaired << " tutor session(s) left waiting for an answer.\n";
    }

    podclass::api::Router router;
    podclass::api::register_core_routes(router);
    podclass::api::register_lesson_routes(router, service, lessons, hub);
    podclass::api::register_tutor_routes(router, tutor);
    std::shared_ptr<podclass::storage::IPodcastRepository> podcast_store = sqlite;
    auto podcasts = std::make_shared<podclass::services::PodcastService>(podcast_store, chain.provider,
                                                                         podclass::services::PodcastServiceOptions{},
                                                                         podclass::services::PodcastRenderDeps{voice, audio_store, hub});
    if (const auto stale = podcasts->recover(); stale && *stale > 0) {
        std::cout << "Marked " << *stale << " unfinished podcast(s) from the last run as failed.\n";
    }
    podclass::api::register_podcast_routes(router, podcasts, podcast_store, hub);
    auto library = std::make_shared<podclass::services::LibraryService>(lessons, tutor_store, podcast_store, sqlite,
                                                                        audio_store);
    podclass::api::register_library_routes(router, library);
    std::shared_ptr<podclass::services::VoicePreviewService> previews;
    if (voice != nullptr) {
        previews = std::make_shared<podclass::services::VoicePreviewService>(voice, audio_store);
    }
    podclass::api::register_voice_routes(
        router,
        [voice](const std::string& language) { return voice != nullptr && voice->can_speak(language); }, previews);
    if (voice != nullptr) {
        std::cout << "Speech: English" << (voice->can_speak("hi") ? " and Hindi" : " only (espeak-ng not found: Hindi lessons stay text-only)")
                  << ".\n";
    }
    podclass::api::register_audio_routes(router, audio_store);
    auto image_store = std::make_shared<podclass::storage::ImageStore>(data_dir / "images");
    podclass::api::register_image_routes(router, image_store);
    std::shared_ptr<podclass::providers::IOCREngine> ocr;
    if (chain.provider->supports_images()) ocr = std::make_shared<podclass::providers::LlmOcrEngine>(chain.provider);
    podclass::api::register_ocr_routes(router, image_store, ocr);
    podclass::api::register_stt_routes(router, listener);
    auto gateway = std::make_shared<podclass::api::ApiGateway>(std::move(router),
                                                               podclass::api::GatewayOptions{});
    podclass::transport::HttpServer server(gateway, options);
    const auto port = server.start();
    if (!port) {
        std::cerr << "error: " << port.error().message << '\n';
        return 2;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::cout << podclass::build_summary() << '\n'
              << "LLM: " << chain.description << " | voice: "
              << (voice ? std::string(voice->name()) : "none (lessons are text only)")
              << " | data: " << data_dir.string() << '\n'
              << "Listening on http://" << options.host << ':' << *port << "/api/v1/health\n";
    if (options.host != "127.0.0.1" && options.host != "localhost") {
        std::cout << "warning: listening beyond this computer; there is no login yet (ADR 0006).\n";
    }
    std::cout << "Press Ctrl+C to stop." << std::endl;  // flush: logs may be piped to a file
    while (g_stop == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::cout << "Stopping...\n";
    server.stop();        // no new requests
    service->shutdown();  // cancels running lessons and joins the workers
    tutor->shutdown();    // cancels running answers
    podcasts->shutdown(); // cancels running scripts
    return 0;
}
