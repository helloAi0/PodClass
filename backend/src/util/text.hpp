// text.hpp - small text helpers built on std::string_view.
//
// std::string_view is a non-owning (pointer, length) view of characters. It
// lets these functions read any string without copying it.
//
// LIFETIME RULE: a string_view must never outlive the string it points into.
//   std::string_view bad = std::string("temp");   // dangles immediately
// The returned views from split_sentences() point into the caller's text, so
// that text must stay alive while the views are used.
#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace podclass::text {

// Removes leading and trailing ASCII whitespace. No allocation.
[[nodiscard]] std::string_view trim(std::string_view s) noexcept;

// Splits text into sentences for text-to-speech chunking.
// A sentence ends at '.', '!', '?', or the Devanagari danda "।" (U+0964, used
// in Hindi), followed by whitespace or the end of the text. Empty pieces are
// dropped and every piece is trimmed. Text is UTF-8.
[[nodiscard]] std::vector<std::string_view> split_sentences(std::string_view s);

// Number of whitespace-separated words (ASCII whitespace).
[[nodiscard]] std::size_t count_words(std::string_view s) noexcept;

}  // namespace podclass::text
