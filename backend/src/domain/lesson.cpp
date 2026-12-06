#include "domain/lesson.hpp"

#include <array>
#include <utility>

namespace podclass {
namespace {

constexpr std::array<std::pair<SegmentKind, std::string_view>, 8> kKindNames{{
    {SegmentKind::Introduction, "introduction"},
    {SegmentKind::Intuition, "intuition"},
    {SegmentKind::Definition, "definition"},
    {SegmentKind::EquationWalkthrough, "equation_walkthrough"},
    {SegmentKind::WorkedExample, "worked_example"},
    {SegmentKind::CodeWalkthrough, "code_walkthrough"},
    {SegmentKind::Recap, "recap"},
    {SegmentKind::Quiz, "quiz"},
}};

}  // namespace

std::string_view to_string(SegmentKind kind) noexcept {
    for (const auto& [k, name] : kKindNames) {
        if (k == kind) {
            return name;
        }
    }
    return "introduction";
}

std::optional<SegmentKind> segment_kind_from_string(std::string_view text) noexcept {
    for (const auto& [k, name] : kKindNames) {
        if (name == text) {
            return k;
        }
    }
    return std::nullopt;
}

nlohmann::json to_json(const Lesson& lesson) {
    nlohmann::json segments = nlohmann::json::array();
    for (const auto& s : lesson.segments) {
        segments.push_back({{"kind", std::string(to_string(s.kind))},
                            {"display_text", s.display_text},
                            {"spoken_text", s.spoken_text}});
    }
    return {{"title", lesson.title},
            {"language", lesson.language},
            {"level", lesson.level},
            {"segments", std::move(segments)}};
}

}  // namespace podclass
