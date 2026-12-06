#include "api/lesson_routes.hpp"

#include <algorithm>

#include "util/ids.hpp"

namespace podclass::api {
namespace {

using nlohmann::json;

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

}  // namespace

json lesson_to_json(const storage::LessonRecord& r) {
    json segments = json::array();
    for (const auto& s : r.segments) {
        segments.push_back(
            {{"index", s.index},
             {"kind", std::string(to_string(s.kind))},
             {"display_text", s.display_text},
             {"spoken_text", s.spoken_text},
             {"audio_url", s.audio_hash.empty() ? json(nullptr)
                                                : json("/api/v1/audio/" + s.audio_hash + ".wav")},
             {"duration_ms", s.duration_ms}});
    }
    json error = nullptr;
    if (r.status == storage::LessonStatus::Failed) {
        error = {{"code", r.error_code}, {"message", r.error_message}};
    }
    return {{"id", r.id},
            {"status", std::string(storage::to_string(r.status))},
            {"title", r.title},
            {"language", r.language},
            {"level", r.level},
            {"error", error},
            {"created_at", r.created_at},
            {"updated_at", r.updated_at},
            {"segments", segments}};
}

void register_lesson_routes(Router& router, std::shared_ptr<services::LessonService> service,
                            std::shared_ptr<storage::ILessonRepository> repository) {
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
                !optional_string(body, "level", lesson.level)) {
                return error_response(400, "invalid_argument",
                                      "notes, language and level must be strings", false,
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
}

}  // namespace podclass::api
