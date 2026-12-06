#include "services/lesson_benchmark.hpp"

#include <gtest/gtest.h>

#include "fakes/fake_llm_provider.hpp"

using namespace podclass;
using namespace podclass::services;

namespace {

std::string valid_lesson_json() {
    nlohmann::json segs = nlohmann::json::array();
    segs.push_back(
        {{"kind", "introduction"}, {"display_text", "Intro"}, {"spoken_text", "Hello."}});
    segs.push_back({{"kind", "intuition"},
                    {"display_text", "Idea"},
                    {"spoken_text", "Think of pushing a cart."}});
    segs.push_back({{"kind", "recap"}, {"display_text", "Recap"}, {"spoken_text", "That is all."}});
    return nlohmann::json{
        {"title", "T"}, {"language", "en"}, {"level", "school"}, {"segments", segs}}
        .dump();
}

}  // namespace

TEST(Benchmark, CountsSuccessesFirstTryAndErrors) {
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    llm->push_text(valid_lesson_json());                    // run 1: first try
    llm->push_text("not json");                             // run 2: invalid ...
    llm->push_text(valid_lesson_json());                    //        ... repaired
    llm->push_error(Error{ErrorCode::RateLimited, "429"});  // run 3: fails
    const ExplanationEngine engine(llm);

    const auto report = run_benchmark(engine, {{"a.txt", "Notes about forces."}}, 3, {}, {});
    ASSERT_EQ(report.runs.size(), 3U);
    EXPECT_EQ(report.summary.total, 3);
    EXPECT_EQ(report.summary.succeeded, 2);
    EXPECT_EQ(report.summary.first_try, 1);
    EXPECT_TRUE(report.runs[1].ok);
    EXPECT_EQ(report.runs[1].attempts, 2);
    EXPECT_FALSE(report.runs[2].ok);
    EXPECT_EQ(report.runs[2].error_code, "rate_limited");
    EXPECT_EQ(report.summary.total_output_tokens, 50 + 100);
}

TEST(Benchmark, CancelledRunIsNotMeasuredAndStopsTheLoop) {
    auto llm = std::make_shared<podclass::testing::FakeLlmProvider>();
    const ExplanationEngine engine(llm);
    std::stop_source stop;
    stop.request_stop();
    const auto report = run_benchmark(engine, {{"a", "x"}, {"b", "y"}}, 5, {}, stop.get_token());
    EXPECT_TRUE(report.runs.empty());
    EXPECT_EQ(report.summary.total, 0);
}

TEST(Benchmark, SummaryPercentilesUseNearestRank) {
    std::vector<BenchmarkRun> runs;
    for (long long ms : {100, 200, 300, 400, 1000}) {
        BenchmarkRun r;
        r.ok = true;
        r.attempts = 1;
        r.millis = ms;
        runs.push_back(r);
    }
    const auto s = summarise(runs);
    EXPECT_EQ(s.median_ms, 300);
    EXPECT_EQ(s.p95_ms, 1000);
    EXPECT_EQ(summarise({}).median_ms, 0);
}

TEST(Benchmark, JsonHasSummaryAndRuns) {
    BenchmarkReport report;
    BenchmarkRun r;
    r.input = "a";
    r.ok = true;
    r.attempts = 1;
    report.runs.push_back(r);
    report.summary = summarise(report.runs);
    const auto j = to_json(report);
    EXPECT_EQ(j["summary"]["succeeded"], 1);
    EXPECT_EQ(j["runs"][0]["input"], "a");
}
