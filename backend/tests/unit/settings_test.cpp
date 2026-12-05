#include "config/settings.hpp"

#include <gtest/gtest.h>

#include <map>
#include <string>

namespace {

using podclass::config::EnvLookup;
using podclass::config::layered;
using podclass::config::load_settings;
using podclass::config::parse_dotenv;

EnvLookup fake_env(std::map<std::string, std::string> values) {
    return [values = std::move(values)](std::string_view name) -> std::optional<std::string> {
        if (const auto it = values.find(std::string(name)); it != values.end()) {
            return it->second;
        }
        return std::nullopt;
    };
}

TEST(ParseDotenv, ReadsKeysValuesCommentsAndQuotes) {
    const auto r = parse_dotenv(
        "# comment\n"
        "\n"
        "GEMINI_API_KEY=abc123\n"
        "export PODCLASS_GEMINI_MODEL = gemini-3.5-flash  # inline comment\n"
        "QUOTED=\"value with # hash\"\n"
        "SINGLE='x y'\r\n"
        "EMPTY=\n");
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->at("GEMINI_API_KEY"), "abc123");
    EXPECT_EQ(r->at("PODCLASS_GEMINI_MODEL"), "gemini-3.5-flash");
    EXPECT_EQ(r->at("QUOTED"), "value with # hash");
    EXPECT_EQ(r->at("SINGLE"), "x y");
    EXPECT_EQ(r->at("EMPTY"), "");
}

TEST(ParseDotenv, ErrorsNameTheLineButNeverTheValue) {
    const auto r = parse_dotenv("GOOD=1\nthis-line-is-secret-ish\n");
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("line 2"), std::string::npos);
    EXPECT_EQ(r.error().message.find("secret"), std::string::npos);

    EXPECT_FALSE(parse_dotenv("1BAD=x"));
    EXPECT_FALSE(parse_dotenv("BAD-KEY=x"));
}

TEST(LoadSettings, DefaultsWhenNothingIsSet) {
    const auto s = load_settings(fake_env({}));
    EXPECT_TRUE(s.gemini_api_key.empty());
    EXPECT_EQ(s.gemini_model, podclass::config::kDefaultGeminiModel);
    EXPECT_FALSE(s.https_proxy.has_value());
}

TEST(LoadSettings, RealEnvironmentOverridesDotenv) {
    const auto env = layered(fake_env({{"GEMINI_API_KEY", "from-env"}}),
                             {{"GEMINI_API_KEY", "from-file"}, {"PODCLASS_GEMINI_MODEL", "m2"}});
    const auto s = load_settings(env);
    EXPECT_EQ(s.gemini_api_key, "from-env");
    EXPECT_EQ(s.gemini_model, "m2");  // only in the file, so the file's value is used
}

TEST(LoadSettings, EmptyValuesCountAsUnset) {
    const auto s = load_settings(fake_env({{"PODCLASS_GEMINI_MODEL", ""}, {"HTTPS_PROXY", ""}}));
    EXPECT_EQ(s.gemini_model, podclass::config::kDefaultGeminiModel);
    EXPECT_FALSE(s.https_proxy.has_value());
}

TEST(LoadSettings, LowercaseProxyVariableIsAccepted) {
    const auto s = load_settings(fake_env({{"https_proxy", "http://p:3128"}}));
    ASSERT_TRUE(s.https_proxy.has_value());
    EXPECT_EQ(*s.https_proxy, "http://p:3128");
}

TEST(Settings, DescribeNeverPrintsTheKey) {
    const auto s = load_settings(fake_env({{"GEMINI_API_KEY", "super-secret-value"}}));
    const auto text = s.describe();
    EXPECT_EQ(text.find("super-secret-value"), std::string::npos);
    EXPECT_NE(text.find("GEMINI_API_KEY=(set)"), std::string::npos);
}

}  // namespace
