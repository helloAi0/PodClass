#include "util/ids.hpp"

#include <gtest/gtest.h>

#include <set>

using namespace podclass::util;

TEST(Ids, LessonIdsHaveTheExpectedShapeAndAreUnique) {
    std::set<std::string> seen;
    for (int i = 0; i < 1000; ++i) {
        const auto id = new_lesson_id();
        EXPECT_TRUE(is_lesson_id(id)) << id;
        seen.insert(id);
    }
    EXPECT_EQ(seen.size(), 1000U);
}

TEST(Ids, ValidatorRejectsAnythingElse) {
    EXPECT_FALSE(is_lesson_id(""));
    EXPECT_FALSE(is_lesson_id("lsn_"));
    EXPECT_FALSE(is_lesson_id("lsn_0123456789abcde"));   // 15 chars
    EXPECT_FALSE(is_lesson_id("lsn_0123456789abcdeg"));  // not hex
    EXPECT_FALSE(is_lesson_id("LSN_0123456789abcdef"));
    EXPECT_FALSE(is_lesson_id("lsn_0123456789ABCDEF"));
    EXPECT_FALSE(is_lesson_id("../etc/passwd"));
    EXPECT_FALSE(is_lesson_id("lsn_0123456789abcdef'; DROP TABLE lessons;--"));
    EXPECT_TRUE(is_lesson_id("lsn_0123456789abcdef"));
}
