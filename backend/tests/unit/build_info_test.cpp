#include "config/build_info.hpp"

#include <gtest/gtest.h>

namespace {

TEST(BuildInfo, CompiledAsCxx20OrNewer) {
    EXPECT_GE(podclass::cxx_standard(), 202002L);
}

TEST(BuildInfo, SummaryNamesProjectAndVersion) {
    const std::string summary = podclass::build_summary();
    EXPECT_NE(summary.find("PodClass"), std::string::npos);
    EXPECT_NE(summary.find("0.1.0"), std::string::npos);
    EXPECT_NE(summary.find("C++20"), std::string::npos);
}

}  // namespace
