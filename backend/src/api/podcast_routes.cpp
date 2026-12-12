#include "api/podcast_routes.hpp"

#include "api/sse.hpp"
#include "api/stream_support.hpp"
#include "services/podcast_events.hpp"
#include "services/podcast_validator.hpp"
#include "util/ids.hpp"

namespace podclass::api {
namespace {

using nlohmann::json;

ApiResponse not_found(const ApiRequest& request) {
    return error_response(404, "not_found", "no such podcast", false, request.request_id);
}

bool optional_string(const json& body, const char* name, std::string& out) {
    const auto it = body.find(name);
    if (it == body.end() || it->is_null()) return true;
    if (!it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

bool optional_int(const json& body, const char* name, int& out) {
    const auto it = body.find(name);
    if (it == body.end() || it->is_null()) return true;
    if (!it->is_number_integer()) return false;
    const auto v = it->get<long long>();
    if (v < 0 || v > 1000) return false;
    out = static_cast<int>(v);
    return true;
}

// {"presenter": "...", "expert": "...", "student": "..."}: any may be missing; false if one is not a string.
bool read_voices(const json& body, HostVoices& out) {
    return optional_string(body, "presenter", out.presenter) && optional_string(body, "expert", out.expert) &&
           optional_string(body, "student", out.student);
}

json voices_to_json(const HostVoices& v, int host_count) {
    json out = {{"presenter", v.presenter}, {"expert", v.expert}};
    if (host_count == 3) out["student"] = v.student;
    return out;
}

bool query_int(const ApiRequest& request, const char* name, int fallback, int& out) {
    const auto it = request.query.find(name);
    if (it == request.query.end()) {
        out = fallback;
        return true;
    }
    try {
        std::size_t used = 0;
        out = std::stoi(it->second, &used);
        return used == it->second.size();
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace

json podcast_to_json(const storage::PodcastRecord& r) {
    json turns = json::array();
    int index = 0;
    std::size_t words = 0;
    for (const auto& t : r.turns) {
        json turn = {{"index", index}, {"speaker", std::string(to_id(t.speaker))}, {"text", t.text}, {"audio_url", nullptr}, {"duration_ms", nullptr}};
        if (static_cast<std::size_t>(index) < r.audio.size() && !r.audio[static_cast<std::size_t>(index)].hash.empty()) {
            const auto& a = r.audio[static_cast<std::size_t>(index)];
            turn["audio_url"] = services::audio_url_for(a.hash);
            turn["duration_ms"] = a.duration_ms;
        }
        turns.push_back(std::move(turn));
        words += count_words(t.text);
        ++index;
    }
    json audio = {{"status", std::string(storage::to_string(r.render))}, {"url", nullptr}, {"duration_ms", nullptr}, {"error", nullptr}};
    if (r.render == storage::RenderStatus::Done) {
        audio["url"] = services::audio_url_for(r.episode_hash);
        audio["duration_ms"] = r.episode_ms;
    }
    if (r.render == storage::RenderStatus::Failed) audio["error"] = {{"code", r.render_error_code}, {"message", r.render_error_message}};
    json error = nullptr;
    if (r.status == storage::PodcastStatus::Failed) error = {{"code", r.error_code}, {"message", r.error_message}};
    return {{"id", r.id},
            {"status", std::string(storage::to_string(r.status))},
            {"title", r.title},
            {"language", r.language},
            {"hosts", r.host_count},
            {"minutes", r.target_minutes},
            {"voices", voices_to_json(r.voices, r.host_count)},
            {"turns", turns},
            {"audio", audio},
            {"word_count", words},
            {"error", error},
            {"created_at", r.created_at},
            {"updated_at", r.updated_at}};
}

void register_podcast_routes(Router& router, std::shared_ptr<services::PodcastService> service,
                             std::shared_ptr<storage::IPodcastRepository> repository,
                             std::shared_ptr<services::EventHub> hub, PodcastRouteOptions options) {
    router.add(Route{Method::Post, "/api/v1/podcasts", [service](const ApiRequest& request) {
                         const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
                         if (!body.is_object()) {
                             return error_response(400, "invalid_argument", "the body must be a JSON object", false, request.request_id);
                         }
                         services::PodcastRequest podcast;
                         bool good = optional_string(body, "notes", podcast.notes) &&
                                     optional_string(body, "language", podcast.options.language) &&
                                     optional_int(body, "hosts", podcast.options.host_count) &&
                                     optional_int(body, "minutes", podcast.options.target_minutes);
                         if (const auto v = body.find("voices"); good && v != body.end() && !v->is_null()) {
                             good = v->is_object() && read_voices(*v, podcast.voices);
                         }
                         if (!good) {
                             return error_response(400, "invalid_argument",
                                                   "notes and language must be strings, hosts and minutes whole numbers, voices an object of strings",
                                                   false, request.request_id);
                         }
                         auto id = service->start(podcast);
                         if (!id) {
                             auto response = error_response(id.error(), request.request_id);
                             if (id.error().code == ErrorCode::RateLimited) response.headers.emplace_back("Retry-After", "5");
                             return response;
                         }
                         auto response = json_response(202, {{"id", *id}, {"status", "generating"}, {"links", {{"self", "/api/v1/podcasts/" + *id}}}});
                         response.headers.emplace_back("Location", "/api/v1/podcasts/" + *id);
                         return response;
                     }});

    router.add(Route{Method::Get, "/api/v1/podcasts", [repository](const ApiRequest& request) {
                         int limit = 20;
                         int offset = 0;
                         if (!query_int(request, "limit", 20, limit) || !query_int(request, "offset", 0, offset)) {
                             return error_response(400, "invalid_argument", "limit and offset must be integers", false, request.request_id);
                         }
                         auto list = repository->list_podcasts(limit, offset);
                         if (!list) return error_response(list.error(), request.request_id);
                         json items = json::array();
                         for (const auto& s : *list) {
                             items.push_back({{"id", s.id},
                                              {"status", std::string(storage::to_string(s.status))},
                                              {"title", s.title},
                                              {"language", s.language},
                                              {"hosts", s.host_count},
                                              {"minutes", s.target_minutes},
                                              {"turn_count", s.turn_count},
                                              {"created_at", s.created_at}});
                         }
                         return json_response(200, {{"podcasts", items}, {"limit", limit}, {"offset", offset}});
                     }});

    router.add(Route{Method::Get, "/api/v1/podcasts/{id}", [repository](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);  // malformed ids never reach the database
                         auto record = repository->get_podcast(id);
                         if (!record) return error_response(record.error(), request.request_id);
                         return json_response(200, podcast_to_json(*record));
                     }});

    router.add(Route{Method::Put, "/api/v1/podcasts/{id}/script", [service, repository](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         if (auto saved = service->edit_script(id, request.body); !saved) {
                             if (saved.error().code == ErrorCode::ParseError) {  // the person's script broke a rule: not an upstream failure
                                 return error_response(422, "invalid_script", saved.error().message, false, request.request_id);
                             }
                             return error_response(saved.error(), request.request_id);
                         }
                         auto record = repository->get_podcast(id);
                         if (!record) return error_response(record.error(), request.request_id);
                         return json_response(200, podcast_to_json(*record));
                     }});

    router.add(Route{Method::Put, "/api/v1/podcasts/{id}/voices", [service](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
                         HostVoices requested;
                         if (!body.is_object() || !read_voices(body, requested)) {
                             return error_response(400, "invalid_argument", "the body must be an object of voice ids", false, request.request_id);
                         }
                         auto voices = service->change_voices(id, requested);
                         if (!voices) return error_response(voices.error(), request.request_id);
                         json out = {{"presenter", voices->presenter}, {"expert", voices->expert}};
                         if (!voices->student.empty()) out["student"] = voices->student;
                         return json_response(200, {{"id", id}, {"voices", out}});
                     }});

    router.add(Route{Method::Post, "/api/v1/podcasts/{id}/cancel", [service](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         if (auto cancelled = service->cancel(id); !cancelled) return error_response(cancelled.error(), request.request_id);
                         return json_response(202, {{"id", id}, {"status", "cancelling"}});
                     }});

    router.add(Route{Method::Delete, "/api/v1/podcasts/{id}", [repository](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         auto record = repository->get_podcast(id);
                         if (!record) return error_response(record.error(), request.request_id);
                         if (record->status == storage::PodcastStatus::Generating) {
                             return error_response(409, "conflict", "the podcast is still being written; cancel it first", false, request.request_id);
                         }
                         if (record->render == storage::RenderStatus::Rendering) {
                             return error_response(409, "conflict", "the podcast is being voiced; cancel that first", false, request.request_id);
                         }
                         if (auto removed = repository->remove_podcast(id); !removed) return error_response(removed.error(), request.request_id);
                         ApiResponse response;
                         response.status = 204;
                         return response;
                     }});

    router.add(Route{Method::Post, "/api/v1/podcasts/{id}/render", [service, repository](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         auto record = repository->get_podcast(id);
                         if (!record) return error_response(record.error(), request.request_id);
                         if (record->status == storage::PodcastStatus::Ready && !service->can_render(record->language)) {
                             return error_response(503, "voice_unavailable",
                                                   "this server has no voice installed for this language (see the setup guide)", false,
                                                   request.request_id);
                         }
                         if (auto started = service->render(id); !started) {
                             auto response = error_response(started.error(), request.request_id);
                             if (started.error().code == ErrorCode::RateLimited) response.headers.emplace_back("Retry-After", "10");
                             return response;
                         }
                         return json_response(202, {{"id", id}, {"audio", {{"status", "rendering"}}}, {"links", {{"events", "/api/v1/podcasts/" + id + "/events"}}}});
                     }});

    router.add(Route{Method::Post, "/api/v1/podcasts/{id}/render/cancel", [service](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_podcast_id(id)) return not_found(request);
                         if (auto cancelled = service->cancel_render(id); !cancelled) return error_response(cancelled.error(), request.request_id);
                         return json_response(202, {{"id", id}, {"audio", {{"status", "cancelling"}}}});
                     }});

    auto open_streams = std::make_shared<std::atomic<std::size_t>>(0);
    router.add(Route{
        Method::Get, "/api/v1/podcasts/{id}/events", [repository, hub, options, open_streams](const ApiRequest& request) {
            const auto id = request.path_params.at("id");
            if (!util::is_podcast_id(id)) return not_found(request);
            if (auto record = repository->get_podcast(id); !record) return error_response(record.error(), request.request_id);
            auto slot = std::make_shared<StreamSlot>(open_streams, options.max_streams);
            if (!slot->held()) {
                auto response = error_response(429, "rate_limited", "too many open event streams; try again shortly", true, request.request_id);
                response.headers.emplace_back("Retry-After", "5");
                return response;
            }
            ApiResponse response;
            response.status = 200;
            response.content_type = "text/event-stream";
            response.headers.emplace_back("Cache-Control", "no-cache");
            response.headers.emplace_back("X-Accel-Buffering", "no");
            const int resume = resume_point(request);
            const auto stop = request.server_stop;
            response.stream = [slot, repository, hub, options, id, resume, stop](StreamSink& sink) {
                int last = resume;
                if (!sink.write(sse_retry(3000))) return;
                const auto send = [&](const std::vector<services::LessonEvent>& events) {
                    for (const auto& event : events) {
                        if (event.id <= last) continue;
                        if (!sink.write(format_sse(event))) return false;
                        last = event.id;
                    }
                    return true;
                };
                while (!stop.stop_requested()) {
                    services::EventHub::Batch batch;
                    if (hub) batch = hub->wait_after(id, last, options.keepalive, stop);
                    if (!batch.known) {  // finished earlier, or before a restart: the database tells the same story
                        auto record = repository->get_podcast(id);
                        if (!record) return;
                        (void)send(services::replay_podcast_events(*record));
                        return;
                    }
                    if (!send(batch.events)) return;
                    if (!batch.events.empty() && batch.events.back().terminal) return;
                    if (batch.closed) return;
                    if (batch.events.empty() && !stop.stop_requested() && !sink.write(sse_keepalive())) return;
                }
            };
            return response;
        }});
}

}  // namespace podclass::api
