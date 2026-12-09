#include "api/tutor_routes.hpp"

#include <optional>
#include <utility>

#include "services/answer_prompt.hpp"
#include "services/tutor_json.hpp"
#include "util/ids.hpp"

namespace podclass::api {
namespace {

using nlohmann::json;

// Longest offset we accept: 24 hours. Anything larger is a broken client, not a real position.
constexpr std::int64_t kMaxOffsetMs = 24LL * 60 * 60 * 1000;
constexpr std::int64_t kMaxSegmentIndex = 1000;

ApiResponse bad_request(const ApiRequest& request, std::string_view message) {
    return error_response(400, "invalid_argument", message, false, request.request_id);
}

ApiResponse tutor_response(int status, const Result<services::TutorView>& view, const ApiRequest& request) {
    if (!view) {
        auto response = error_response(view.error(), request.request_id);
        if (view.error().code == ErrorCode::RateLimited) {
            response.headers.emplace_back("Retry-After", "5");
        }
        response.headers.emplace_back("Cache-Control", "no-store");
        return response;
    }
    auto response = json_response(status, services::tutor_view_to_json(*view));
    response.headers.emplace_back("Cache-Control", "no-store");
    return response;
}

// Reads a JSON object body; nullopt (and a 400 in `error`) otherwise.
std::optional<json> read_object(const ApiRequest& request, ApiResponse& error) {
    json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
    if (!body.is_object()) {
        error = bad_request(request, "the body must be a JSON object");
        return std::nullopt;
    }
    return std::optional<json>(std::move(body));  // explicit: newer nlohmann_json makes the implicit form ambiguous
}

// Reads a required whole number in [0, max]. Floats, strings and out-of-range values are refused.
bool whole_number(const json& body, const char* name, std::int64_t max, int& out) {
    const auto it = body.find(name);
    if (it == body.end() || !it->is_number_integer()) {
        return false;
    }
    const auto value = it->get<std::int64_t>();
    if (value < 0 || value > max) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

// 404 for a malformed id, without touching the database.
bool valid_id(const ApiRequest& request, ApiResponse& error, std::string& id) {
    id = request.path_params.at("id");
    if (!util::is_lesson_id(id)) {
        error = error_response(404, "not_found", "no such lesson", false, request.request_id);
        return false;
    }
    return true;
}

}  // namespace

void register_tutor_routes(Router& router, std::shared_ptr<services::TutorService> service) {
    router.add(Route{Method::Get, "/api/v1/lessons/{id}/tutor", [service](const ApiRequest& request) {
                         ApiResponse error;
                         std::string id;
                         if (!valid_id(request, error, id)) {
                             return error;
                         }
                         return tutor_response(200, service->get(id), request);
                     }});

    router.add(Route{Method::Post, "/api/v1/lessons/{id}/tutor/segment-finished",
                     [service](const ApiRequest& request) {
                         ApiResponse error;
                         std::string id;
                         if (!valid_id(request, error, id)) {
                             return error;
                         }
                         const auto body = read_object(request, error);
                         if (!body) {
                             return error;
                         }
                         int index = 0;
                         if (!whole_number(*body, "index", kMaxSegmentIndex, index)) {
                             return bad_request(request, "index must be a whole number from 0 to 1000");
                         }
                         return tutor_response(200, service->segment_finished(id, index), request);
                     }});

    router.add(Route{Method::Post, "/api/v1/lessons/{id}/tutor/interrupt", [service](const ApiRequest& request) {
                         ApiResponse error;
                         std::string id;
                         if (!valid_id(request, error, id)) {
                             return error;
                         }
                         const auto body = read_object(request, error);
                         if (!body) {
                             return error;
                         }
                         int segment = 0;
                         int offset = 0;
                         if (!whole_number(*body, "segment_index", kMaxSegmentIndex, segment) ||
                             !whole_number(*body, "offset_ms", kMaxOffsetMs, offset)) {
                             return bad_request(request,
                                                "segment_index and offset_ms must be whole numbers (offset in "
                                                "milliseconds, at most 24 hours)");
                         }
                         return tutor_response(200, service->interrupt(id, segment, offset), request);
                     }});

    router.add(Route{Method::Post, "/api/v1/lessons/{id}/tutor/questions", [service](const ApiRequest& request) {
                         ApiResponse error;
                         std::string id;
                         if (!valid_id(request, error, id)) {
                             return error;
                         }
                         const auto body = read_object(request, error);
                         if (!body) {
                             return error;
                         }
                         std::string question;
                         if (const auto it = body->find("question"); it != body->end() && !it->is_null()) {
                             if (!it->is_string()) {
                                 return bad_request(request, "question must be a string");
                             }
                             question = it->get<std::string>();
                         }
                         services::AnswerStyle style = services::AnswerStyle::Free;
                         if (const auto it = body->find("style"); it != body->end() && !it->is_null()) {
                             const auto parsed = it->is_string()
                                                     ? services::answer_style_from_string(it->get<std::string>())
                                                     : std::nullopt;
                             if (!parsed) {
                                 return bad_request(request,
                                                    "style must be one of free, simpler, deeper, example, quiz");
                             }
                             style = *parsed;
                         }
                         if (question.empty()) {
                             // A quick-action button sends only a style; a free question must be typed.
                             question = std::string(services::quick_action_question(style));
                         }
                         return tutor_response(202, service->ask(id, question, style), request);
                     }});

    router.add(Route{Method::Post, "/api/v1/lessons/{id}/tutor/resume", [service](const ApiRequest& request) {
                         ApiResponse error;
                         std::string id;
                         if (!valid_id(request, error, id)) {
                             return error;
                         }
                         return tutor_response(200, service->resume(id), request);
                     }});
}

}  // namespace podclass::api
