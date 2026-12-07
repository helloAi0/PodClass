// http_range.hpp - the "Range: bytes=..." request header (RFC 9110 §14), single range only.
#pragma once

#include <cstdint>
#include <string_view>

namespace podclass::api {

struct ByteRange {
    std::uint64_t first = 0;
    std::uint64_t last = 0;  // inclusive
    [[nodiscard]] std::uint64_t length() const noexcept { return last - first + 1; }
};

enum class RangeStatus {
    None,           // no (or an unusable, ignorable) header: send the whole file, 200
    Satisfiable,    // `range` is valid: send 206
    Unsatisfiable,  // starts beyond the end: 416
};

struct RangeResult {
    RangeStatus status = RangeStatus::None;
    ByteRange range;
};

// Forms: "bytes=0-99", "bytes=100-" (to the end), "bytes=-500" (the last 500).
// Multiple ranges, other units and malformed text are ignored (None): a server
// may answer the whole file. An end past the file is clamped.
[[nodiscard]] RangeResult parse_range(std::string_view header, std::uint64_t file_size);

}  // namespace podclass::api
