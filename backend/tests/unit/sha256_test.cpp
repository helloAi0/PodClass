#include "util/sha256.hpp"

#include <gtest/gtest.h>

using namespace podclass::util;

TEST(Sha256, NistVectors) {
    EXPECT_EQ(sha256_hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(sha256_hex("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Sha256, MillionAs) {
    Sha256 h;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) {
        h.update(chunk);
    }
    EXPECT_EQ(h.hex_digest(), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(Sha256, IncrementalEqualsOneShotForAwkwardChunkSizes) {
    std::string data;
    for (int i = 0; i < 1000; ++i) {
        data.push_back(static_cast<char>(i * 7));
    }
    const auto expected = sha256_hex(data);
    for (const std::size_t step : {1U, 3U, 55U, 56U, 63U, 64U, 65U, 127U}) {
        Sha256 h;
        for (std::size_t i = 0; i < data.size(); i += step) {
            h.update(std::string_view(data).substr(i, step));
        }
        EXPECT_EQ(h.hex_digest(), expected) << "step " << step;
    }
}
