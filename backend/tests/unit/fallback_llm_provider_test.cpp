#include "providers/fallback_llm_provider.hpp"

#include <gtest/gtest.h>

#include <memory>

#include "fakes/fake_llm_provider.hpp"

namespace {

using namespace podclass;
using podclass::providers::FallbackLlmProvider;
using podclass::testing::FakeLlmProvider;

struct Chain : ::testing::Test {
    std::shared_ptr<FakeLlmProvider> first = std::make_shared<FakeLlmProvider>();
    std::shared_ptr<FakeLlmProvider> second = std::make_shared<FakeLlmProvider>();
    providers::LlmRequest req;
    FallbackLlmProvider make() { return FallbackLlmProvider({first, second}); }
};

TEST_F(Chain, FirstProviderAnswersSecondIsUntouched) {
    first->push_text("one");
    auto chain = make();
    EXPECT_EQ(chain.complete(req, {})->text, "one");
    EXPECT_TRUE(second->requests.empty());
    EXPECT_EQ(chain.last_used(), "fake");
}

TEST_F(Chain, RateLimitedFallsThroughToNext) {
    first->push_error(Error{ErrorCode::RateLimited, "429"});
    second->push_text("two");
    auto chain = make();
    EXPECT_EQ(chain.complete(req, {})->text, "two");
    EXPECT_EQ(first->requests.size(), 1U);
}

TEST_F(Chain, UnavailableAndTimeoutAlsoFallThrough) {
    first->push_error(Error{ErrorCode::ProviderUnavailable, "down"});
    second->push_text("ok");
    EXPECT_TRUE(make().complete(req, {}));
    first->push_error(Error{ErrorCode::Timeout, "slow"});
    second->push_text("ok");
    EXPECT_TRUE(make().complete(req, {}));
}

TEST_F(Chain, OtherErrorsStopTheChain) {
    for (auto code : {ErrorCode::InvalidArgument, ErrorCode::ContentBlocked, ErrorCode::ParseError,
                      ErrorCode::Cancelled}) {
        first->push_error(Error{code, "x"});
        const auto r = make().complete(req, {});
        ASSERT_FALSE(r);
        EXPECT_EQ(r.error().code, code);
    }
    EXPECT_TRUE(second->requests.empty());
}

TEST_F(Chain, AllFailingReportsEveryProvider) {
    first->push_error(Error{ErrorCode::RateLimited, "quota gone"});
    second->push_error(Error{ErrorCode::Timeout, "too slow"});
    const auto r = make().complete(req, {});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Timeout);  // the last failure's code
    EXPECT_NE(r.error().message.find("quota gone"), std::string::npos);
    EXPECT_NE(r.error().message.find("too slow"), std::string::npos);
}

TEST_F(Chain, EmptyChainAndCancellation) {
    EXPECT_EQ(FallbackLlmProvider({}).complete(req, {}).error().code,
              ErrorCode::ProviderUnavailable);
    first->push_error(Error{ErrorCode::RateLimited, "429"});
    std::stop_source src;
    src.request_stop();
    EXPECT_EQ(make().complete(req, src.get_token()).error().code, ErrorCode::Cancelled);
}

}  // namespace
