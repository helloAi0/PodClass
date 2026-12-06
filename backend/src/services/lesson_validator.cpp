#include "services/lesson_validator.hpp"

#include <nlohmann/json-schema.hpp>

#include "podclass/services/lesson_schema.hpp"  // generated: kLessonSchemaJson

namespace podclass::services {
namespace {

using nlohmann::json;

// Collects every schema error instead of stopping at the first one.
class CollectingErrorHandler final : public nlohmann::json_schema::basic_error_handler {
public:
    explicit CollectingErrorHandler(std::vector<std::string>& out, std::size_t max)
        : out_(out), max_(max) {}

    void error(const json::json_pointer& ptr, const json& instance,
               const std::string& message) override {
        basic_error_handler::error(ptr, instance, message);  // marks "has errors"
        if (out_.size() < max_) {
            const std::string where = ptr.to_string().empty() ? "/" : ptr.to_string();
            out_.push_back("at " + where + ": " + message);
        }
    }

private:
    std::vector<std::string>& out_;
    std::size_t max_;
};

const nlohmann::json_schema::json_validator& validator() {
    // Built once, thread-safe (C++11 "magic statics").
    static const nlohmann::json_schema::json_validator instance = [] {
        nlohmann::json_schema::json_validator v;
        v.set_root_schema(lesson_schema());
        return v;
    }();
    return instance;
}

// LaTeX or code in spoken_text would be read aloud literally ("backslash frac").
std::string_view latex_marker(std::string_view spoken) {
    static constexpr std::string_view kMarkers[] = {"$", "\\", "^{", "_{", "```", "\\frac"};
    for (const auto marker : kMarkers) {
        if (spoken.find(marker) != std::string_view::npos) {
            return marker;
        }
    }
    return {};
}

void strip_for_llm(json& node) {
    if (node.is_object()) {
        for (const char* key : {"$schema", "additionalProperties", "minLength", "maxLength"}) {
            node.erase(key);
        }
        for (auto& [key, value] : node.items()) {
            strip_for_llm(value);
        }
    } else if (node.is_array()) {
        for (auto& item : node) {
            strip_for_llm(item);
        }
    }
}

}  // namespace

const json& lesson_schema() {
    static const json schema = json::parse(kLessonSchemaJson);
    return schema;
}

json lesson_schema_for_llm() {
    json copy = lesson_schema();
    strip_for_llm(copy);
    return copy;
}

std::vector<std::string> find_lesson_problems(const json& lesson, std::size_t max_problems) {
    std::vector<std::string> problems;
    CollectingErrorHandler handler(problems, max_problems);
    validator().validate(lesson, handler);
    if (handler) {
        return problems;  // shape is wrong; teaching rules would only add noise
    }

    const auto& segments = lesson["segments"];
    for (std::size_t i = 0; i < segments.size() && problems.size() < max_problems; ++i) {
        const auto spoken = segments[i]["spoken_text"].get<std::string>();
        if (const auto marker = latex_marker(spoken); !marker.empty()) {
            problems.push_back("segment " + std::to_string(i + 1) + " spoken_text contains '" +
                               std::string(marker) +
                               "'; spoken_text must be plain words (say 'x squared', not x^2)");
        }
    }
    if (problems.size() < max_problems && segments.front()["kind"] != "introduction") {
        problems.emplace_back("the first segment must have kind 'introduction'");
    }
    bool has_recap = false;
    for (const auto& s : segments) {
        has_recap = has_recap || s["kind"] == "recap";
    }
    if (!has_recap && problems.size() < max_problems) {
        problems.emplace_back("the lesson must contain a segment of kind 'recap'");
    }
    return problems;
}

Result<Lesson> parse_lesson(std::string_view text) {
    const json parsed = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (parsed.is_discarded()) {
        return Error{ErrorCode::ParseError, "the answer is not valid JSON"};
    }
    const auto problems = find_lesson_problems(parsed);
    if (!problems.empty()) {
        std::string message = "the lesson has " + std::to_string(problems.size()) + " problem(s):";
        for (const auto& p : problems) {
            message += "\n- " + p;
        }
        return Error{ErrorCode::ParseError, message};
    }

    Lesson lesson;
    lesson.title = parsed["title"].get<std::string>();
    lesson.language = parsed["language"].get<std::string>();
    lesson.level = parsed["level"].get<std::string>();
    for (const auto& s : parsed["segments"]) {
        // Schema validation guarantees kind is one of the enum values.
        lesson.segments.push_back(Segment{*segment_kind_from_string(s["kind"].get<std::string>()),
                                          s["display_text"].get<std::string>(),
                                          s["spoken_text"].get<std::string>()});
    }
    return lesson;
}

}  // namespace podclass::services
