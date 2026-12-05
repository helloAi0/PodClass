#include "providers/gemini/gemini_provider.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <nlohmann/json.hpp>
#include <stop_token>
#include <string>

#include "fakes/fake_http_client.hpp"

namespace {

using nlohmann::json;
using podclass::Error;
using podclass::ErrorCode;
using podclass::providers::LlmRequest;
using podclass::providers::gemini::build_request_body;
using podclass::providers::gemini::GeminiConfig;
using podclass::providers::gemini::GeminiProvider;
using podclass::providers::gemini::parse_response;
using podclass::testing::FakeHttpClient;

// A successful generateContent response, in the documented shape.
constexpr const char* kOkBody = R"({
  "candidates": [{
    "content": {"role": "model", "parts": [{"text": "{\"title\":"}, {"text": "\"Newton\"}"}]},
    "finishReason": "STOP"
  }],
  "usageMetadata": {"promptTokenCount": 120, "candidatesTokenCount": 45, "totalTokenCount": 165},
  "modelVersion": "gemini-3.5-flash"
})";

LlmRequest lesson_request() {
    LlmRequest r;
    r.system_instruction = "You are a patient tutor. Return JSON only.";
    r.user_content = "<source_material>F = ma</source_material>";
    r.response_schema = json{{"type", "object"},
                             {"properties", {{"title", {{"type", "string"}}}}},
                             {"required", {"title"}}};
    return r;
}

GeminiConfig test_config() {
    GeminiConfig c;
    c.api_key = "test-key-not-real";
    c.model = "gemini-3.5-flash";
    return c;
}

// --- build_request_body ---------------------------------------------------------

TEST(GeminiRequest, SeparatesSystemInstructionFromUserContent) {
    const json body = build_request_body(lesson_request());
    EXPECT_EQ(body["systemInstruction"]["parts"][0]["text"],
              "You are a patient tutor. Return JSON only.");
    ASSERT_EQ(body["contents"].size(), 1U);
    EXPECT_EQ(body["contents"][0]["role"], "user");
    EXPECT_EQ(body["contents"][0]["parts"][0]["text"], "<source_material>F = ma</source_material>");
}

TEST(GeminiRequest, AsksForJsonMatchingTheSchema) {
    const json body = build_request_body(lesson_request());
    const json& config = body["generationConfig"];
    EXPECT_EQ(config["responseMimeType"], "application/json");
    EXPECT_EQ(config["responseJsonSchema"]["required"][0], "title");
    EXPECT_DOUBLE_EQ(config["temperature"].get<double>(), 0.4);
    EXPECT_EQ(config["maxOutputTokens"], 8192);
}

TEST(GeminiRequest, PlainTextRequestHasNoSchemaFields) {
    LlmRequest r = lesson_request();
    r.response_schema.reset();
    const json body = build_request_body(r);
    EXPECT_FALSE(body["generationConfig"].contains("responseMimeType"));
    EXPECT_FALSE(body["generationConfig"].contains("responseJsonSchema"));
}

// --- parse_response ----------------------------------------------------------

TEST(GeminiParse, JoinsTextPartsAndReadsUsage) {
    const auto r = parse_response(200, kOkBody, "gemini-3.5-flash");
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->text, R"({"title":"Newton"})");
    EXPECT_EQ(json::parse(r->text)["title"], "Newton");
    EXPECT_EQ(r->finish_reason, "STOP");
    EXPECT_EQ(r->input_tokens, 120);
    EXPECT_EQ(r->output_tokens, 45);
    EXPECT_EQ(r->model, "gemini-3.5-flash");
}

TEST(GeminiParse, SkipsThoughtParts) {
    const auto r = parse_response(200, R"({"candidates":[{"content":{"parts":[
        {"text":"thinking...","thought":true},{"text":"answer"}]},"finishReason":"STOP"}]})",
                                  "m");
    ASSERT_TRUE(r);
    EXPECT_EQ(r->text, "answer");
    EXPECT_EQ(r->model, "m");  // falls back to the requested model
}

struct StatusCase {
    int status;
    ErrorCode expected;
};

class GeminiHttpErrors : public ::testing::TestWithParam<StatusCase> {};

TEST_P(GeminiHttpErrors, MapToErrorCodes) {
    const auto [status, expected] = GetParam();
    const auto r = parse_response(
        status, R"({"error":{"code":0,"message":"details here","status":"SOME_STATUS"}})", "m");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, expected);
    EXPECT_NE(r.error().message.find(std::to_string(status)), std::string::npos);
    EXPECT_NE(r.error().message.find("SOME_STATUS: details here"), std::string::npos);
}

INSTANTIATE_TEST_SUITE_P(Statuses, GeminiHttpErrors,
                         ::testing::Values(StatusCase{400, ErrorCode::InvalidArgument},
                                           StatusCase{401, ErrorCode::ProviderUnavailable},
                                           StatusCase{403, ErrorCode::ProviderUnavailable},
                                           StatusCase{404, ErrorCode::ProviderUnavailable},
                                           StatusCase{429, ErrorCode::RateLimited},
                                           StatusCase{500, ErrorCode::ProviderUnavailable},
                                           StatusCase{503, ErrorCode::ProviderUnavailable},
                                           StatusCase{504, ErrorCode::Timeout}));

TEST(GeminiParse, LongProviderMessagesAreTruncated) {
    const std::string body =
        R"({"error":{"message":")" + std::string(1000, 'x') + R"(","status":"INTERNAL"}})";
    const auto r = parse_response(500, body, "m");
    ASSERT_FALSE(r);
    EXPECT_LT(r.error().message.size(), 400U);
}

TEST(GeminiParse, BlockedPromptIsContentBlocked) {
    const auto r = parse_response(200, R"({"promptFeedback":{"blockReason":"SAFETY"}})", "m");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ContentBlocked);
}

TEST(GeminiParse, SafetyFinishIsContentBlocked) {
    const auto r = parse_response(
        200, R"({"candidates":[{"content":{"parts":[]},"finishReason":"SAFETY"}]})", "m");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ContentBlocked);
}

TEST(GeminiParse, TruncatedAnswerIsParseError) {
    const auto r = parse_response(
        200,
        R"({"candidates":[{"content":{"parts":[{"text":"{\"tit"}]},"finishReason":"MAX_TOKENS"}]})",
        "m");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ParseError);
}

TEST(GeminiParse, MalformedOrEmptyBodiesAreErrorsNotCrashes) {
    EXPECT_EQ(parse_response(200, "not json", "m").error().code, ErrorCode::ProviderUnavailable);
    EXPECT_EQ(parse_response(200, "", "m").error().code, ErrorCode::ProviderUnavailable);
    EXPECT_EQ(parse_response(200, "{}", "m").error().code, ErrorCode::ParseError);
    EXPECT_EQ(parse_response(200, R"({"candidates":[]})", "m").error().code, ErrorCode::ParseError);
    EXPECT_EQ(parse_response(200, R"({"candidates":[{"finishReason":"STOP"}]})", "m").error().code,
              ErrorCode::ParseError);
    EXPECT_EQ(parse_response(502, "<html>Bad gateway</html>", "m").error().code,
              ErrorCode::ProviderUnavailable);
}

// --- GeminiProvider with a fake HTTP client --------------------------------------

TEST(GeminiProvider, SendsKeyInHeaderNotUrl) {
    auto http = std::make_shared<FakeHttpClient>();
    http->push_response(200, kOkBody);
    GeminiProvider provider(test_config(), http);

    const auto r = provider.complete(lesson_request(), std::stop_token{});
    ASSERT_TRUE(r) << r.error().message;

    ASSERT_EQ(http->requests.size(), 1U);
    const auto& req = http->requests[0];
    EXPECT_EQ(req.method, "POST");
    EXPECT_EQ(req.url,
              "https://generativelanguage.googleapis.com/v1beta/models/"
              "gemini-3.5-flash:generateContent");
    EXPECT_EQ(req.url.find("test-key-not-real"), std::string::npos);  // no key in URL

    bool has_key_header = false;
    for (const auto& [name, value] : req.headers) {
        if (name == "x-goog-api-key" && value == "test-key-not-real") {
            has_key_header = true;
        }
    }
    EXPECT_TRUE(has_key_header);
    EXPECT_EQ(json::parse(req.body)["contents"][0]["role"], "user");
}

TEST(GeminiProvider, MissingApiKeyFailsWithoutNetworkCall) {
    auto http = std::make_shared<FakeHttpClient>();
    GeminiConfig config = test_config();
    config.api_key.clear();
    GeminiProvider provider(config, http);

    const auto r = provider.complete(lesson_request(), std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::ProviderUnavailable);
    EXPECT_TRUE(http->requests.empty());
}

TEST(GeminiProvider, AlreadyCancelledTokenMeansNoNetworkCall) {
    auto http = std::make_shared<FakeHttpClient>();
    GeminiProvider provider(test_config(), http);
    std::stop_source source;
    source.request_stop();

    const auto r = provider.complete(lesson_request(), source.get_token());
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Cancelled);
    EXPECT_TRUE(http->requests.empty());
}

TEST(GeminiProvider, TransportErrorsPassThrough) {
    auto http = std::make_shared<FakeHttpClient>();
    http->push_error(Error{ErrorCode::Timeout, "no response within 60 s"});
    GeminiProvider provider(test_config(), http);

    const auto r = provider.complete(lesson_request(), std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::Timeout);
}

TEST(GeminiProvider, ErrorMessagesNeverContainTheApiKey) {
    auto http = std::make_shared<FakeHttpClient>();
    http->push_response(401,
                        R"({"error":{"message":"API key not valid","status":"UNAUTHENTICATED"}})");
    GeminiProvider provider(test_config(), http);

    const auto r = provider.complete(lesson_request(), std::stop_token{});
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().message.find("test-key-not-real"), std::string::npos);
    EXPECT_NE(r.error().message.find("GEMINI_API_KEY"), std::string::npos);
}

TEST(GeminiProvider, WorksThroughTheInterface) {
    auto http = std::make_shared<FakeHttpClient>();
    http->push_response(200, kOkBody);
    std::unique_ptr<podclass::providers::ILLMProvider> llm =
        std::make_unique<GeminiProvider>(test_config(), http);

    EXPECT_EQ(llm->name(), "gemini");
    EXPECT_TRUE(llm->complete(lesson_request(), std::stop_token{}));
}

}  // namespace
