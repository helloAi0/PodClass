// lesson.hpp - the lesson model: the unit everything else (audio, tutor state,
// library) is built around. See ARCHITECTURE.md §8.
#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace podclass {

enum class SegmentKind {
    Introduction,
    Intuition,
    Definition,
    EquationWalkthrough,
    WorkedExample,
    CodeWalkthrough,
    Recap,
    Quiz,
};

[[nodiscard]] std::string_view to_string(SegmentKind kind) noexcept;
[[nodiscard]] std::optional<SegmentKind> segment_kind_from_string(std::string_view text) noexcept;

struct Segment {
    SegmentKind kind{SegmentKind::Introduction};
    std::string display_text;  // shown: may contain LaTeX ($$...$$) or code
    std::string spoken_text;   // heard: plain words only

    friend bool operator==(const Segment&, const Segment&) = default;
};

struct Lesson {
    std::string title;
    std::string language;  // "en" | "hi" | "hinglish"
    std::string level;     // "school" | "undergraduate" | "postgraduate"
    std::vector<Segment> segments;

    friend bool operator==(const Lesson&, const Lesson&) = default;
};

// JSON in the shape of schemas/lesson.schema.json.
[[nodiscard]] nlohmann::json to_json(const Lesson& lesson);

}  // namespace podclass
