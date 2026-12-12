#include "util/ids.hpp"

#include <cstdint>
#include <random>

namespace podclass::util {

std::string random_hex(std::size_t chars) {
    thread_local std::mt19937_64 engine{std::random_device{}()};
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(chars);
    std::uint64_t bits = 0;
    int left = 0;
    for (std::size_t i = 0; i < chars; ++i) {
        if (left < 4) {
            bits = engine();
            left = 64;
        }
        out.push_back(kHex[bits & 0xFU]);
        bits >>= 4U;
        left -= 4;
    }
    return out;
}

std::string new_lesson_id() {
    return "lsn_" + random_hex(16);
}

std::string new_image_id() {
    return "img_" + random_hex(16);
}

bool is_image_id(std::string_view text) noexcept {
    if (text.size() != 20 || text.substr(0, 4) != "img_") return false;
    for (const char c : text.substr(4)) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

std::string new_podcast_id() {
    return "pod_" + random_hex(16);
}

bool is_podcast_id(std::string_view text) noexcept {
    if (text.size() != 20 || text.substr(0, 4) != "pod_") return false;
    for (const char c : text.substr(4)) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool is_lesson_id(std::string_view text) noexcept {
    if (text.size() != 20 || text.substr(0, 4) != "lsn_") {
        return false;
    }
    for (const char c : text.substr(4)) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

}  // namespace podclass::util
