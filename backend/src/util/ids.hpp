// ids.hpp - random, unguessable identifiers ("lsn_" + 16 hex characters).
// Lessons are private to their owner; guessable sequential ids would let
// anyone enumerate them (OWASP API1, broken object-level authorisation).
#pragma once

#include <string>
#include <string_view>

namespace podclass::util {

[[nodiscard]] std::string random_hex(std::size_t chars);
[[nodiscard]] std::string new_lesson_id();
// True for exactly what new_lesson_id() produces. Handlers validate path
// parameters with it before touching the database.
[[nodiscard]] bool is_lesson_id(std::string_view text) noexcept;
// Photo uploads: "img_" + 16 hex characters.
[[nodiscard]] std::string new_image_id();
[[nodiscard]] bool is_image_id(std::string_view text) noexcept;
// Podcast episodes: "pod_" + 16 hex characters.
[[nodiscard]] std::string new_podcast_id();
[[nodiscard]] bool is_podcast_id(std::string_view text) noexcept;

}  // namespace podclass::util
