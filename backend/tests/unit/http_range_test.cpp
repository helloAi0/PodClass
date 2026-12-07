#include "api/http_range.hpp"

#include <gtest/gtest.h>

using namespace podclass::api;

namespace {
RangeResult r(const char* h, std::uint64_t size = 1000) {
    return parse_range(h, size);
}
}  // namespace

TEST(HttpRange, ClosedRange) {
    const auto x = r("bytes=0-99");
    ASSERT_EQ(x.status, RangeStatus::Satisfiable);
    EXPECT_EQ(x.range.first, 0U);
    EXPECT_EQ(x.range.last, 99U);
    EXPECT_EQ(x.range.length(), 100U);
}

TEST(HttpRange, OpenEndedRangeGoesToTheLastByte) {
    const auto x = r("bytes=900-");
    ASSERT_EQ(x.status, RangeStatus::Satisfiable);
    EXPECT_EQ(x.range.last, 999U);
}

TEST(HttpRange, SuffixRangeIsTheLastNBytes) {
    const auto x = r("bytes=-100");
    ASSERT_EQ(x.status, RangeStatus::Satisfiable);
    EXPECT_EQ(x.range.first, 900U);
    EXPECT_EQ(x.range.last, 999U);
    EXPECT_EQ(r("bytes=-5000").range.first, 0U);  // longer than the file: all of it
}

TEST(HttpRange, EndPastTheFileIsClamped) {
    EXPECT_EQ(r("bytes=500-99999").range.last, 999U);
}

TEST(HttpRange, StartBeyondTheEndIsUnsatisfiable) {
    EXPECT_EQ(r("bytes=1000-").status, RangeStatus::Unsatisfiable);
    EXPECT_EQ(r("bytes=5000-6000").status, RangeStatus::Unsatisfiable);
    EXPECT_EQ(r("bytes=-0").status, RangeStatus::Unsatisfiable);
    EXPECT_EQ(parse_range("bytes=0-", 0).status, RangeStatus::Unsatisfiable);
}

TEST(HttpRange, UnusableHeadersAreIgnored) {
    for (const char* h :
         {"", "bytes", "bytes=", "bytes=abc-", "bytes=5-2", "items=0-5", "bytes=0-5,10-20",
          "bytes=-", "bytes=--5", "bytes=+1-5", "bytes= 1-5", "bytes=99999999999999999999-"}) {
        EXPECT_EQ(r(h).status, RangeStatus::None) << h;
    }
}
