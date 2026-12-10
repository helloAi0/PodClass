#include "api/lesson_routes.hpp"

#include <algorithm>
#include <atomic>

#include "api/sse.hpp"
#include "services/lesson_events.hpp"
#include "services/lesson_json.hpp"
#include "util/ids.hpp"

namespace podclass::api {
namespace {

using nlohmann::json;
using services::lesson_to_json;

nlohmann::json summary_to_json(const storage::LessonSummary& s) {
    return {{"id", s.id},
            {"status", std::string(storage::to_string(s.status))},
            {"title", s.title},
            {"language", s.language},
            {"level", s.level},
            {"created_at", s.created_at},
            {"segment_count", s.segment_count}};
}

// Reads an optional string field; false if it is present but not a string.
bool optional_string(const json& body, const char* name, std::string& out) {
    const auto it = body.find(name);
    if (it == body.end() || it->is_null()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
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

// Last-Event-ID from the header (what browsers send) or ?last_event_id=.
int resume_point(const ApiRequest& request) {
    std::string raw = request.header("last-event-id");
    if (raw.empty()) {
        const auto it = request.query.find("last_event_id");
        if (it != request.query.end()) {
            raw = it->second;
        }
    }
    try {
        std::size_t used = 0;
        const int value = std::stoi(raw, &used);
        return used == raw.size() && value > 0 ? value : 0;
    } catch (const std::exception&) {
        return 0;
    }
}

// Counts open streams; the slot is released when the stream ends.
struct StreamSlot {
    std::shared_ptr<std::atomic<std::size_t>> count;
    StreamSlot(std::shared_ptr<std::atomic<std::size_t>> c, std::size_t max) : count(std::move(c)) {
        if (count->fetch_add(1) >= max) {
            count->fetch_sub(1);
            count.reset();
        }
    }
    StreamSlot(const StreamSlot&) = delete;
    StreamSlot& operator=(const StreamSlot&) = delete;
    ~StreamSlot() {
        if (count) {
            count->fetch_sub(1);
        }
    }
    [[nodiscard]] bool held() const { return count != nullptr; }
};

}  // namespace

void register_lesson_routes(Router& router, std::shared_ptr<services::LessonService> service,
                            std::shared_ptr<storage::ILessonRepository> repository,
                            std::shared_ptr<services::EventHub> hub, LessonRouteOptions options) {
    router.add(Route{
        Method::Post, "/api/v1/lessons", [service](const ApiRequest& request) {
            const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
            if (!body.is_object()) {
                return error_response(400, "invalid_argument", "the body must be a JSON object",
                                      false, request.request_id);
            }
            services::LessonRequest lesson;
            if (!optional_string(body, "notes", lesson.notes) ||
                !optional_string(body, "language", lesson.language) ||
                !optional_string(body, "level", lesson.level) ||
                !optional_string(body, "voice", lesson.voice)) {
                return error_response(400, "invalid_argument",
                                      "notes, language, level and voice must be strings", false,
                                      request.request_id);
            }
            auto id = service->start(lesson);
            if (!id) {
                auto response = error_response(id.error(), request.request_id);
                if (id.error().code == ErrorCode::RateLimited) {
                    response.headers.emplace_back("Retry-After", "5");
                }
                return response;
            }
            auto response = json_response(202, {{"id", *id},
                                                {"status", "generating"},
                                                {"links", {{"self", "/api/v1/lessons/" + *id}}}});
            response.headers.emplace_back("Location", "/api/v1/lessons/" + *id);
            return response;
        }});

    router.add(Route{Method::Get, "/api/v1/lessons/{id}", [repository](const ApiRequest& request) {
                         const auto& id = request.path_params.at("id");
                         if (!util::is_lesson_id(id)) {  // malformed ids never reach the database
                             return error_response(404, "not_found", "no such lesson", false,
                                                   request.request_id);
                         }
                         auto record = repository->get(id);
                         if (!record) {
                             return error_response(record.error(), request.request_id);
                         }
                         return json_response(200, lesson_to_json(*record));
                     }});

    router.add(Route{
        Method::Get, "/api/v1/lessons", [repository](const ApiRequest& request) {
            int limit = 20;
            int offset = 0;
            if (!query_int(request, "limit", 20, limit) ||
                !query_int(request, "offset", 0, offset)) {
                return error_response(400, "invalid_argument", "limit and offset must be integers",
                                      false, request.request_id);
            }
            auto list = repository->list(limit, offset);
            if (!list) {
                return error_response(list.error(), request.request_id);
            }
            json items = json::array();
            for (const auto& s : *list) {
                items.push_back(summary_to_json(s));
            }
            return json_response(200, {{"lessons", items}, {"limit", limit}, {"offset", offset}});
        }});

    router.add(
        Route{Method::Post, "/api/v1/lessons/{id}/cancel", [service](const ApiRequest& request) {
                  const auto& id = request.path_params.at("id");
                  if (!util::is_lesson_id(id)) {
                      return error_response(404, "not_found", "no such lesson", false,
                                            request.request_id);
                  }
                  if (auto cancelled = service->cancel(id); !cancelled) {
                      return error_response(cancelled.error(), request.request_id);
                  }
                  return json_response(202, {{"id", id}, {"status", "cancelling"}});
              }});

    auto open_streams = std::make_shared<std::atomic<std::size_t>>(0);
    router.add(Route{
        Method::Get, "/api/v1/lessons/{id}/events",
        [repository, hub, options, open_streams](const ApiRequest& request) {
            const auto id = request.path_params.at("id");
            if (!util::is_lesson_id(id)) {
                return error_response(404, "not_found", "no such lesson", false,
                                      request.request_id);
            }
            if (auto record = repository->get(id); !record) {
                return error_response(record.error(), request.request_id);
            }
            auto slot = std::make_shared<StreamSlot>(open_streams, options.max_streams);
            if (!slot->held()) {
                auto response = error_response(429, "rate_limited",
                                               "too many open event streams; try again shortly",
                                               true, request.request_id);
                response.headers.emplace_back("Retry-After", "5");
                return response;
            }

            ApiResponse response;
            response.status = 200;
            response.content_type = "text/event-stream";
            response.headers.emplace_back("Cache-Control", "no-cache");
            response.headers.emplace_back("X-Accel-Buffering", "no");  // proxies must not buffer
            const int resume = resume_point(request);
            const auto stop = request.server_stop;
            response.stream = [slot, repository, hub, options, id, resume, stop](StreamSink& sink) {
                int last = resume;
                if (!sink.write(sse_retry(3000))) {
                    return;
                }
                const auto send = [&](const std::vector<services::LessonEvent>& events) {
                    for (const auto& event : events) {
                        if (event.id <= last) {
                            continue;
                        }
                        if (!sink.write(format_sse(event))) {
                            return false;
                        }
                        last = event.id;
                    }
                    return true;
                };
                while (!stop.stop_requested()) {
                    services::EventHub::Batch batch;
                    if (hub) {
                        batch = hub->wait_after(id, last, options.keepalive, stop);
                    }
                    if (!batch.known) {
                        // Not in memory (finished long ago, or before a restart):
                        // the database says the same thing, with the same ids.
                        auto record = repository->get(id);
                        if (!record) {
                            return;
                        }
                        const auto events = services::replay_events(*record);
                        if (!send(events)) {
                            return;
                        }
                        return;  // finished lessons end here; an unregistered "generating" one
                                 // cannot progress
                    }
                    if (!send(batch.events)) {
                        return;
                    }
                    if (!batch.events.empty() && batch.events.back().terminal) {
                        return;
                    }
                    if (batch.closed) {
                        return;
                    }
                    if (batch.events.empty() && !stop.stop_requested() &&
                        !sink.write(sse_keepalive())) {
                        return;
                    }
                }
            };
            return response;
        }});
}

}  // namespace podclass::api
