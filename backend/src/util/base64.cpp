#include "util/base64.hpp"

#include <cstdint>

namespace podclass::util {

std::string base64_encode(std::string_view bytes) {
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const auto n = (static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i])) << 16) |
                       (static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i + 1])) << 8) |
                       static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i + 2]));
        out.push_back(kAlphabet[(n >> 18) & 63U]);
        out.push_back(kAlphabet[(n >> 12) & 63U]);
        out.push_back(kAlphabet[(n >> 6) & 63U]);
        out.push_back(kAlphabet[n & 63U]);
    }
    const std::size_t left = bytes.size() - i;
    if (left == 1) {
        const auto n = static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i])) << 16;
        out.push_back(kAlphabet[(n >> 18) & 63U]);
        out.push_back(kAlphabet[(n >> 12) & 63U]);
        out += "==";
    } else if (left == 2) {
        const auto n = (static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i])) << 16) |
                       (static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[i + 1])) << 8);
        out.push_back(kAlphabet[(n >> 18) & 63U]);
        out.push_back(kAlphabet[(n >> 12) & 63U]);
        out.push_back(kAlphabet[(n >> 6) & 63U]);
        out.push_back('=');
    }
    return out;
}

}  // namespace podclass::util
