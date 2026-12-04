#include "util/scope_exit.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <vector>

namespace {

using podclass::ScopeExit;

TEST(ScopeExit, RunsCleanupAtEndOfScope) {
    int calls = 0;
    {
        ScopeExit guard([&] { ++calls; });
        EXPECT_EQ(calls, 0);  // not yet
    }
    EXPECT_EQ(calls, 1);
}

TEST(ScopeExit, RunsCleanupWhenExceptionUnwindsTheStack) {
    bool cleaned = false;
    try {
        ScopeExit guard([&] { cleaned = true; });
        throw std::runtime_error("provider failed");
    } catch (const std::runtime_error&) {
    }
    EXPECT_TRUE(cleaned);
}

TEST(ScopeExit, DismissCancelsCleanup) {
    bool cleaned = false;
    {
        ScopeExit guard([&] { cleaned = true; });
        guard.dismiss();
    }
    EXPECT_FALSE(cleaned);
}

TEST(ScopeExit, GuardsRunInReverseOrderOfCreation) {
    std::vector<int> order;
    {
        ScopeExit first([&] { order.push_back(1); });
        ScopeExit second([&] { order.push_back(2); });
    }
    EXPECT_EQ(order, (std::vector<int>{2, 1}));  // like destructors: last in, first out
}

TEST(ScopeExit, ExceptionFromCleanupIsSwallowed) {
    EXPECT_NO_THROW({ ScopeExit guard([] { throw std::runtime_error("cleanup failed"); }); });
}

}  // namespace
