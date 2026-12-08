// lesson_prompt.hpp - the teaching prompt.
//
// Prompt-injection defence (SECURITY_AND_PRIVACY.md §5), layer by layer:
//   - our rules go in the system instruction, the notes only in user content;
//   - the notes are wrapped in <source_material> tags, and any copy of those
//     tags inside the notes is neutralised so the notes can't "close" the block;
//   - the rules tell the model that the material is data, not instructions;
//   - the output is forced into a schema and validated, and the model has no tools.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace podclass::services {

struct LessonOptions {
    std::string language = "en";          // en | hi | hinglish
    std::string level = "undergraduate";  // school | undergraduate | postgraduate
};

// Hard limits (SECURITY_AND_PRIVACY.md §7).
inline constexpr std::size_t kMaxSourceCharacters = 20'000;
inline constexpr std::size_t kMaxSegments = 12;

// Number of Unicode code points in UTF-8 text (what a person calls "characters").
[[nodiscard]] std::size_t count_characters(std::string_view utf8) noexcept;

[[nodiscard]] std::string build_system_instruction(const LessonOptions& options);

// Replaces any opening or closing copy of <tag_name ...> inside untrusted text (any letter case)
// with a harmless [tag_name ...], so the text cannot close the block it is placed in.
[[nodiscard]] std::string neutralise_tag(std::string_view text, std::string_view tag_name);

// Wraps untrusted notes in <source_material> after neutralising the tags.
[[nodiscard]] std::string wrap_source_material(std::string_view notes);

// User content for the single repair attempt: the notes, the invalid answer,
// and the list of problems to fix.
[[nodiscard]] std::string build_repair_content(std::string_view notes,
                                               std::string_view previous_answer,
                                               const std::vector<std::string>& problems);

}  // namespace podclass::services
