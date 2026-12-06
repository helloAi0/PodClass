#include "providers/openai_compat/openai_compat_provider.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <nlohmann/json.hpp>

#include "fakes/fake_http_client.hpp"
#include "services/lesson_validator.hpp"

namespace {

using nlohmann::json;
using namespace podclass;
using namespace podclass::providers;
using namespace podclass::providers::openai_compat;
using podclass::testing::FakeHttpClient;

constexpr const char* kOk = R"({
  "model": "openai/gpt-oss-120b",
  "choices": [{"index":0,"message":{"role":"assistant","content":"{\"a\":1}"},"finish_reason":"stop"}],
  "usage": {"prompt_tokens": 80, "completion_tokens": 20}
})";

LlmRequest request_with_schema() {
    LlmRequest r;
    r.system_instruction = "sys";
    r.user_content = "user";
    r.response_schema = services::lesson_schema_for_llm();
    return r;
}

OpenAiCompatConfig groq() {
    OpenAiCompatConfig c;
    c.api_key = "gsk-test-not-real";
    return c;
}

TEST(StrictSchema, ClosesObjectsRequiresAllPropertiesDropsLengthKeywords) {
    const json s = make_strict_schema(services::lesson_schema());
    EXPECT_FALSE(s.contains("$schema"));
    EXPECT_EQ(s["additionalProperties"], false);
    const json& seg = s["properties"]["segments"]["items"];
    EXPECT_EQ(seg["additionalProperties"], false);
    EXPECT_EQ(seg["required"].size(), 3U);
    EXPECT_FALSE(s["properties"]["title"].contains("maxLength"));
    EXPECT_FALSE(s["properties"]["segments"].contains("maxItems"));
    EXPECT_EQ(seg["properties"]["kind"]["enum"].size(), 8U);  // enums kept
}

TEST(OpenAiCompatRequest, BuildsChatCompletionBody) {
    const json b = build_request_body(groq(), request_with_schema());
    EXPECT_EQ(b["model"], "openai/gpt-oss-120b");
    EXPECT_EQ(b["messages"][0]["role"], "system");
    EXPECT_EQ(b["messages"][0]["content"], "sys");
    EXPECT_EQ(b["messages"][1]["role"], "user");
    EXPECT_EQ(b["stream"], false);
    EXPECT_EQ(b["response_format"]["type"], "json_schema");
    EXPECT_EQ(b["response_format"]["json_schema"]["strict"], true);
    EXPECT_EQ(b["response_format"]["json_schema"]["schema"]["additionalProperties"], false);
}

TEST(OpenAiCompatRequest, NoSchemaMeansNoResponseFormat) {
    LlmRequest r = request_with_schema();
    r.response_schema.reset();
    EXPECT_FALSE(build_request_body(groq(), r).contains("response_format"));
}

TEST(OpenAiCompatParse, ReadsTextModelAndUsage) {
    const auto r = parse_response(200, kOk, "groq", "m");
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->text, "{\"a\":1}");
    EXPECT_EQ(r->model, "openai/gpt-oss-120b");
    EXPECT_EQ(r->input_tokens, 80);
    EXPECT_EQ(r->output_tokens, 20);
}

struct Case {
    int status;
    ErrorCode code;
};
class OpenAiCompatErrors : public ::testing::TestWithParam<Case> {};
TEST_P(OpenAiCompatErrors, MapStatusToErrorCode) {
    const auto [status, code] = GetParam();
    const auto r = parse_response(status, R"({"error":{"message":"why","type":"t"}})", "groq", "m");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, code);
    EXPECT_NE(r.error().message.find("groq HTTP " + std::to_string(status)), std::string::npos);
}
INSTANTIATE_TEST_SUITE_P(Statuses, OpenAiCompatErrors,
                         ::testing::Values(Case{400, ErrorCode::InvalidArgument},
                                           Case{401, ErrorCode::ProviderUnavailable},
                                           Case{404, ErrorCode::ProviderUnavailable},
                                           Case{429, ErrorCode::RateLimited},
                                           Case{500, ErrorCode::ProviderUnavailable},
                                           Case{503, ErrorCode::ProviderUnavailable},
                                           Case{504, ErrorCode::Timeout}));

TEST(OpenAiCompatParse, FinishReasonsAndMalformedBodies) {
    EXPECT_EQ(
        parse_response(200, R"({"choices":[{"message":{"content":"x"},"finish_reason":"length"}]})",
                       "g", "m")
            .error()
            .code,
        ErrorCode::ParseError);
    EXPECT_EQ(
        parse_response(
            200, R"({"choices":[{"message":{"content":""},"finish_reason":"content_filter"}]})",
            "g", "m")
            .error()
            .code,
        ErrorCode::ContentBlocked);
    EXPECT_EQ(parse_response(200, "nope", "g", "m").error().code, ErrorCode::ProviderUnavailable);
    EXPECT_EQ(parse_response(200, "{}", "g", "m").error().code, ErrorCode::ParseError);
    EXPECT_EQ(
        parse_response(200, R"({"choices":[{"message":{"content":""},"finish_reason":"stop"}]})",
                       "g", "m")
            .error()
            .code,
        ErrorCode::ParseError);
}

TEST(OpenAiCompatProvider, SendsBearerTokenToChatCompletionsUrl) {
    auto http = std::make_shared<FakeHttpClient>();
    http->push_response(200, kOk);
    OpenAiCompatProvider p(groq(), http);
    ASSERT_TRUE(p.complete(request_with_schema(), {}));
    const auto& req = http->requests.at(0);
    EXPECT_EQ(req.url, "https://api.groq.com/openai/v1/chat/completions");
    EXPECT_EQ(req.url.find("gsk-test"), std::string::npos);
    bool bearer = false;
    for (const auto& [n, v] : req.headers)
        bearer = bearer || (n == "Authorization" && v == "Bearer gsk-test-not-real");
    EXPECT_TRUE(bearer);
    EXPECT_EQ(p.name(), "groq");
}

TEST(OpenAiCompatProvider, MissingKeyFailsWithoutNetworkCallButLocalNeedsNone) {
    auto http = std::make_shared<FakeHttpClient>();
    OpenAiCompatConfig c = groq();
    c.api_key.clear();
    EXPECT_EQ(OpenAiCompatProvider(c, http).complete(request_with_schema(), {}).error().code,
              ErrorCode::ProviderUnavailable);
    EXPECT_TRUE(http->requests.empty());

    c.require_api_key = false;
    c.provider_name = "local";
    c.base_url = "http://127.0.0.1:8080/v1";
    http->push_response(200, kOk);
    OpenAiCompatProvider local(c, http);
    ASSERT_TRUE(local.complete(request_with_schema(), {}));
    for (const auto& [n, v] : http->requests.at(0).headers) EXPECT_NE(n, "Authorization");
}

TEST(OpenAiCompatProvider, CancelledTokenMeansNoCallAndErrorsHideTheKey) {
    auto http = std::make_shared<FakeHttpClient>();
    std::stop_source src;
    src.request_stop();
    EXPECT_EQ(OpenAiCompatProvider(groq(), http)
                  .complete(request_with_schema(), src.get_token())
                  .error()
                  .code,
              ErrorCode::Cancelled);
    EXPECT_TRUE(http->requests.empty());

    http->push_response(401, R"({"error":{"message":"Invalid API Key"}})");
    const auto r = OpenAiCompatProvider(groq(), http).complete(request_with_schema(), {});
    EXPECT_EQ(r.error().message.find("gsk-test"), std::string::npos);
}

}  // namespace
