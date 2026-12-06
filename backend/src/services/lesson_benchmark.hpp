// lesson_benchmark.hpp - measure how reliably and how fast the LLM chain turns
// notes into valid lessons (Gate G5). The harness is tested with fakes; the
// real numbers come from running `podclass-cli bench` with real keys.
#pragma once

#include <chrono>
#include <nlohmann/json.hpp>
#include <stop_token>
#include <string>
#include <vector>

#include "services/explanation_engine.hpp"

namespace podclass::services {

struct BenchmarkInput {
    std::string name;  // e.g. the file name
    std::string notes;
};

struct BenchmarkRun {
    std::string input;
    bool ok = false;
    int attempts = 0;        // 1 or 2 when ok
    std::string error_code;  // when !ok
    std::string model;       // when ok
    int input_tokens = 0;
    int output_tokens = 0;
    long long millis = 0;
};

struct BenchmarkSummary {
    int total = 0;
    int succeeded = 0;
    int first_try = 0;        // succeeded with attempts == 1
    long long median_ms = 0;  // over all runs
    long long p95_ms = 0;
    long long total_output_tokens = 0;
};

struct BenchmarkReport {
    std::vector<BenchmarkRun> runs;
    BenchmarkSummary summary;
};

// Runs every input `runs_per_input` times, sequentially (parallel calls would
// hit the free-tier rate limits and measure the limiter, not the model).
// Stops early, keeping what it has, once `token` is stopped.
[[nodiscard]] BenchmarkReport run_benchmark(const ExplanationEngine& engine,
                                            const std::vector<BenchmarkInput>& inputs,
                                            int runs_per_input, const LessonOptions& options,
                                            std::stop_token token);

[[nodiscard]] BenchmarkSummary summarise(const std::vector<BenchmarkRun>& runs);
[[nodiscard]] nlohmann::json to_json(const BenchmarkReport& report);

}  // namespace podclass::services
