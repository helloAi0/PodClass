#include "transport/url.hpp"

#include <gtest/gtest.h>

namespace {

using podclass::ErrorCode;
using podclass::transport::parse_proxy;
using podclass::transport::parse_url;

TEST(ParseUrl, SplitsHttpsUrl) {
    const auto u = parse_url(
        "https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash:generateContent");
    ASSERT_TRUE(u) << u.error().message;
    EXPECT_EQ(u->scheme, "https");
    EXPECT_EQ(u->host, "generativelanguage.googleapis.com");
    EXPECT_EQ(u->port, 443);
    EXPECT_EQ(u->path, "/v1beta/models/gemini-3.5-flash:generateContent");
    EXPECT_EQ(u->origin(), "https://generativelanguage.googleapis.com:443");
}

TEST(ParseUrl, ExplicitPortAndDefaultPath) {
    const auto u = parse_url("https://api.groq.com:8443");
    ASSERT_TRUE(u);
    EXPECT_EQ(u->port, 8443);
    EXPECT_EQ(u->path, "/");
}

TEST(ParseUrl, PlainHttpOnlyForLocalhost) {
    EXPECT_TRUE(parse_url("http://127.0.0.1:8080/v1/chat/completions"));
    EXPECT_TRUE(parse_url("http://localhost:8080/"));
    EXPECT_TRUE(parse_url("http://[::1]:8080/"));
    const auto remote = parse_url("http://api.example.com/v1");
    ASSERT_FALSE(remote);
    EXPECT_EQ(remote.error().code, ErrorCode::InvalidArgument);
}

TEST(ParseUrl, RejectsBadInput) {
    EXPECT_FALSE(parse_url("generativelanguage.googleapis.com/v1"));  // no scheme
    EXPECT_FALSE(parse_url("ftp://example.com/"));
    EXPECT_FALSE(parse_url("https:///path"));                   // no host
    EXPECT_FALSE(parse_url("https://user:pass@example.com/"));  // credentials in URL
    EXPECT_FALSE(parse_url("https://example.com:99999/"));
    EXPECT_FALSE(parse_url("https://example.com:abc/"));
}

TEST(ParseProxy, AcceptsHttpProxyOnAnyHost) {
    const auto p = parse_proxy("http://proxy.college.example:3128");
    ASSERT_TRUE(p);
    EXPECT_EQ(p->host, "proxy.college.example");
    EXPECT_EQ(p->port, 3128);
}

TEST(ParseProxy, RejectsNonHttpProxy) {
    EXPECT_FALSE(parse_proxy("https://proxy.example:3128"));
    EXPECT_FALSE(parse_proxy("socks5://proxy.example:1080"));
    EXPECT_FALSE(parse_proxy("proxy.example:3128"));
}

}  // namespace
