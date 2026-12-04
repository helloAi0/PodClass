#include "util/text.hpp"

namespace podclass::text {
namespace {

constexpr std::string_view kWhitespace = " \t\r\n\f\v";
constexpr std::string_view kDanda = "\xE0\xA5\xA4";  // U+0964 "।" encoded as UTF-8

bool is_space(char c) noexcept {
    return kWhitespace.find(c) != std::string_view::npos;
}

// If a sentence terminator starts at position i, returns its length in bytes
// (1 for ASCII, 3 for the danda), otherwise 0.
std::size_t terminator_length(std::string_view s, std::size_t i) noexcept {
    const char c = s[i];
    if (c == '.' || c == '!' || c == '?') {
        return 1;
    }
    if (s.substr(i, kDanda.size()) == kDanda) {
        return kDanda.size();
    }
    return 0;
}

}  // namespace

std::string_view trim(std::string_view s) noexcept {
    const auto first = s.find_first_not_of(kWhitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = s.find_last_not_of(kWhitespace);
    return s.substr(first, last - first + 1);
}

std::vector<std::string_view> split_sentences(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t start = 0;
    std::size_t i = 0;
    while (i < s.size()) {
        const std::size_t len = terminator_length(s, i);
        if (len == 0) {
            ++i;
            continue;
        }
        // Swallow runs like "?!" or "..." so they stay with their sentence.
        std::size_t end = i + len;
        while (end < s.size() && terminator_length(s, end) > 0) {
            end += terminator_length(s, end);
        }
        // Only a real boundary if followed by whitespace or the end of text,
        // so "3.14" and "e.g.x" are not split.
        if (end == s.size() || is_space(s[end])) {
            const auto piece = trim(s.substr(start, end - start));
            if (!piece.empty()) {
                out.push_back(piece);
            }
            start = end;
        }
        i = end;
    }
    const auto rest = trim(s.substr(start));
    if (!rest.empty()) {
        out.push_back(rest);
    }
    return out;
}

std::size_t count_words(std::string_view s) noexcept {
    std::size_t words = 0;
    bool in_word = false;
    for (const char c : s) {
        if (is_space(c)) {
            in_word = false;
        } else if (!in_word) {
            in_word = true;
            ++words;
        }
    }
    return words;
}

}  // namespace podclass::text
