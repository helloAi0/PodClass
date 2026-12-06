#include "services/lesson_benchmark.hpp"

#include <algorithm>
#include <cmath>

namespace podclass::services {
namespace {

// Nearest-rank percentile of a sorted, non-empty vector.
long long percentile(const std::vector<long long>& sorted, double p) {
    const auto rank = static_cast<std::size_t>(std::ceil(p * static_cast<double>(sorted.size())));
    return sorted[std::clamp<std::size_t>(rank, 1, sorted.size()) - 1];
}

}  // namespace

BenchmarkSummary summarise(const std::vector<BenchmarkRun>& runs) {
    BenchmarkSummary s;
    s.total = static_cast<int>(runs.size());
    std::vector<long long> times;
    for (const auto& r : runs) {
        times.push_back(r.millis);
        if (r.ok) {
            ++s.succeeded;
            if (r.attempts == 1) {
                ++s.first_try;
            }
            s.total_output_tokens += r.output_tokens;
        }
    }
    if (!times.empty()) {
        std::sort(times.begin(), times.end());
        s.median_ms = percentile(times, 0.5);
        s.p95_ms = percentile(times, 0.95);
    }
    return s;
}

BenchmarkReport run_benchmark(const ExplanationEngine& engine,
                              const std::vector<BenchmarkInput>& inputs, int runs_per_input,
                              const LessonOptions& options, std::stop_token token) {
    BenchmarkReport report;
    for (const auto& input : inputs) {
        for (int i = 0; i < runs_per_input; ++i) {
            if (token.stop_requested()) {
                report.summary = summarise(report.runs);
                return report;
            }
            BenchmarkRun run;
            run.input = input.name;
            const auto started = std::chrono::steady_clock::now();
            auto result = engine.generate(input.notes, options, token);
            run.millis = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started)
                             .count();
            if (result) {
                run.ok = true;
                run.attempts = result->attempts;
                run.model = result->model;
                run.input_tokens = result->input_tokens;
                run.output_tokens = result->output_tokens;
            } else {
                run.error_code = std::string(to_string(result.error().code));
                if (result.error().code == ErrorCode::Cancelled) {
                    break;  // not a measurement
                }
            }
            report.runs.push_back(std::move(run));
        }
    }
    report.summary = summarise(report.runs);
    return report;
}

nlohmann::json to_json(const BenchmarkReport& report) {
    nlohmann::json runs = nlohmann::json::array();
    for (const auto& r : report.runs) {
        runs.push_back({{"input", r.input},
                        {"ok", r.ok},
                        {"attempts", r.attempts},
                        {"error", r.error_code},
                        {"model", r.model},
                        {"input_tokens", r.input_tokens},
                        {"output_tokens", r.output_tokens},
                        {"ms", r.millis}});
    }
    const auto& s = report.summary;
    return {{"summary",
             {{"total", s.total},
              {"succeeded", s.succeeded},
              {"first_try", s.first_try},
              {"median_ms", s.median_ms},
              {"p95_ms", s.p95_ms},
              {"total_output_tokens", s.total_output_tokens}}},
            {"runs", runs}};
}

}  // namespace podclass::services
