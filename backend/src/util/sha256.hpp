// sha256.hpp - SHA-256 (FIPS 180-4), used to name audio files by their content.
// Self-contained so the storage layer needs no crypto library; checked against
// the NIST test vectors in tests/unit/sha256_test.cpp. Not for passwords.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace podclass::util {

class Sha256 {
public:
    Sha256() noexcept;
    void update(std::span<const std::uint8_t> data) noexcept;
    void update(std::string_view text) noexcept;
    // Finishes the hash and returns 64 lowercase hex characters. The object
    // must not be used afterwards.
    [[nodiscard]] std::string hex_digest() noexcept;

private:
    void process_block(const std::uint8_t* block) noexcept;

    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> buffer_{};
    std::size_t buffered_ = 0;
    std::uint64_t total_bytes_ = 0;
};

[[nodiscard]] std::string sha256_hex(std::span<const std::uint8_t> data);
[[nodiscard]] std::string sha256_hex(std::string_view text);

}  // namespace podclass::util
