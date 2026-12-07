#include "api/http_range.hpp"

#include <charconv>
#include <optional>

namespace podclass::api {
namespace {

// Digits only (no sign, no spaces); nullopt if empty, malformed or too large.
std::optional<std::uint64_t> number(std::string_view text) {
    if (text.empty() || text.size() > 18) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

RangeResult parse_range(std::string_view header, std::uint64_t file_size) {
    constexpr std::string_view prefix = "bytes=";
    if (header.substr(0, prefix.size()) != prefix) {
        return {};
    }
    header.remove_prefix(prefix.size());
    if (header.find(',') != std::string_view::npos) {
        return {};  // multipart ranges are not supported: answer in full
    }
    const auto dash = header.find('-');
    if (dash == std::string_view::npos) {
        return {};
    }
    const auto left = header.substr(0, dash);
    const auto right = header.substr(dash + 1);

    RangeResult result;
    if (left.empty()) {  // suffix: the last N bytes
        const auto n = number(right);
        if (!n) {
            return {};
        }
        if (*n == 0 || file_size == 0) {
            return {RangeStatus::Unsatisfiable, {}};
        }
        const std::uint64_t length = *n < file_size ? *n : file_size;
        result.range = {file_size - length, file_size - 1};
        result.status = RangeStatus::Satisfiable;
        return result;
    }
    const auto first = number(left);
    if (!first) {
        return {};
    }
    std::uint64_t last = file_size == 0 ? 0 : file_size - 1;
    if (!right.empty()) {
        const auto parsed = number(right);
        if (!parsed || *parsed < *first) {
            return {};  // invalid: ignore the header
        }
        if (*parsed < last) {
            last = *parsed;
        }
    }
    if (*first >= file_size) {
        return {RangeStatus::Unsatisfiable, {}};
    }
    result.range = {*first, last};
    result.status = RangeStatus::Satisfiable;
    return result;
}

}  // namespace podclass::api
