#include "domain/result.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>

namespace {

using podclass::Error;
using podclass::ErrorCode;
using podclass::Result;

// A tiny example of the style the whole backend will use.
Result<int> parse_level(std::string_view text) {
    if (text == "beginner") {
        return 1;
    }
    if (text == "intermediate") {
        return 2;
    }
    if (text == "advanced") {
        return 3;
    }
    return Error{ErrorCode::InvalidArgument, "unknown level"};
}

TEST(Result, HoldsValueOnSuccess) {
    const Result<int> r = parse_level("intermediate");
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(static_cast<bool>(r));
    EXPECT_EQ(r.value(), 2);
    EXPECT_EQ(*r, 2);
}

TEST(Result, HoldsErrorOnFailure) {
    const Result<int> r = parse_level("expert");
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(r.error().message, "unknown level");
}

TEST(Result, ValueOnFailureThrowsBadResultAccess) {
    const Result<int> r = parse_level("expert");
    EXPECT_THROW((void)r.value(), podclass::BadResultAccess);
}

TEST(Result, ValueOrReturnsFallbackOnlyOnFailure) {
    EXPECT_EQ(parse_level("advanced").value_or(1), 3);
    EXPECT_EQ(parse_level("???").value_or(1), 1);
}

TEST(Result, MapTransformsValueAndPassesErrorThrough) {
    auto to_label = [](int level) { return "level-" + std::to_string(level); };

    const Result<std::string> ok = parse_level("beginner").map(to_label);
    ASSERT_TRUE(ok);
    EXPECT_EQ(*ok, "level-1");

    const Result<std::string> failed = parse_level("???").map(to_label);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, ErrorCode::InvalidArgument);
}

TEST(Result, AndThenChainsStepsAndStopsAtFirstError) {
    auto max_segments = [](int level) -> Result<int> {
        if (level > 2) {
            return Error{ErrorCode::RateLimited, "advanced lessons limited today"};
        }
        return level * 6;
    };

    EXPECT_EQ(*parse_level("intermediate").and_then(max_segments), 12);

    const auto limited = parse_level("advanced").and_then(max_segments);
    ASSERT_FALSE(limited);
    EXPECT_EQ(limited.error().code, ErrorCode::RateLimited);

    const auto invalid = parse_level("???").and_then(max_segments);
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, ErrorCode::InvalidArgument);  // first error wins
}

TEST(Result, WorksWithMoveOnlyTypes) {
    Result<std::unique_ptr<int>> r = std::make_unique<int>(42);
    ASSERT_TRUE(r);
    std::unique_ptr<int> owned = std::move(r).value();
    ASSERT_NE(owned, nullptr);
    EXPECT_EQ(*owned, 42);
}

TEST(Result, ArrowOperatorReachesMembers) {
    const Result<std::string> r = std::string("display_text");
    EXPECT_EQ(r->size(), 12U);
}

TEST(ResultVoid, DefaultAndOkMeanSuccess) {
    const Result<void> a;
    const Result<void> b = podclass::ok();
    EXPECT_TRUE(a);
    EXPECT_TRUE(b);
    EXPECT_NO_THROW(b.value());
}

TEST(ResultVoid, CarriesErrorAndThrowsOnValue) {
    const Result<void> r = Error{ErrorCode::Cancelled, "interrupted by student"};
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
    EXPECT_THROW(r.value(), podclass::BadResultAccess);
}

TEST(ErrorCode, HasStableSnakeCaseNames) {
    EXPECT_EQ(podclass::to_string(ErrorCode::NotFound), "not_found");
    EXPECT_EQ(podclass::to_string(ErrorCode::ProviderUnavailable), "provider_unavailable");
    EXPECT_EQ(podclass::to_string(ErrorCode::Cancelled), "cancelled");
}

TEST(Error, ComparesByCodeAndMessage) {
    EXPECT_EQ((Error{ErrorCode::Timeout, "x"}), (Error{ErrorCode::Timeout, "x"}));
    EXPECT_NE((Error{ErrorCode::Timeout, "x"}), (Error{ErrorCode::Internal, "x"}));
}

}  // namespace
