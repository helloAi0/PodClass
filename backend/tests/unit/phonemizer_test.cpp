#include "providers/phonemizer.hpp"

#include <gtest/gtest.h>

#include <filesystem>

using namespace podclass;
using namespace podclass::providers;

TEST(SplitIpaOutput, OneStringPerSentenceMarkersRemovedBlanksCollapsed) {
    const auto lines = split_ipa_output("nəmˈʌsteː\n ʋˈoːlʈeːɟ (en)vˈəʊltɪdʒ(hi)   ɔːɾ \n\n  \nˈoːm_kaː\r\n");
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0], "nəmˈʌsteː");
    EXPECT_EQ(lines[1], "ʋˈoːlʈeːɟ vˈəʊltɪdʒ ɔːɾ");
    EXPECT_EQ(lines[2], "ˈoːm kaː");
}

TEST(SplitIpaOutput, OnlyRealLanguageMarkersAreRemoved) {
    const auto lines = split_ipa_output("a(b)c (en-us)x(hi) (verylonglanguagename)");
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0], "a(b)c x (verylonglanguagename)");
}

TEST(SplitIpaOutput, EmptyInputGivesNothing) {
    EXPECT_TRUE(split_ipa_output("").empty());
    EXPECT_TRUE(split_ipa_output("\n\n \n").empty());
}

TEST(Utf8ToCodepoints, DecodesAllLengths) {
    const auto cps = utf8_to_codepoints("a\xC3\xA9\xE0\xA4\xA8\xF0\x9F\x98\x80");  // a é न 😀
    ASSERT_EQ(cps.size(), 4U);
    EXPECT_EQ(cps[0], 0x61);
    EXPECT_EQ(cps[1], 0xE9);
    EXPECT_EQ(cps[2], 0x928);
    EXPECT_EQ(cps[3], 0x1F600);
}

TEST(Utf8ToCodepoints, MalformedBytesBecomeReplacementCharacters) {
    for (const auto& bad : {std::string("\xFF"), std::string("\xC0\x80"), std::string("\xE0\x80\x80"),
                                  std::string("\xED\xA0\x80"), std::string("\xE0\xA4"), std::string("\xF4\x90\x80\x80")}) {
        const auto cps = utf8_to_codepoints(bad);
        ASSERT_FALSE(cps.empty());
        for (const auto cp : cps) EXPECT_EQ(cp, 0xFFFD) << bad.size();
    }
    EXPECT_EQ(utf8_to_codepoints("a\xFF" "b").size(), 3U);
}

TEST(EspeakPhonemizer, RefusesExecutableNamesAShellCouldMisread) {
    for (const char* bad : {"espeak-ng; rm -rf /", "espeak-ng\"", "a|b", "a&b", "$(x)", "`x`", "a>b", "a%PATH%", ""}) {
        const auto made = make_espeak_phonemizer(bad);
        ASSERT_FALSE(made.has_value()) << bad;
        EXPECT_EQ(made.error().code, ErrorCode::InvalidArgument) << bad;
    }
}

TEST(EspeakPhonemizer, MissingProgramMeansHindiIsUnavailable) {
    const auto made = make_espeak_phonemizer("definitely-not-installed-espeak");
    ASSERT_FALSE(made.has_value());
    EXPECT_EQ(made.error().code, ErrorCode::ProviderUnavailable);
}

// Runs only where espeak-ng is installed (the developer's machine); skipped elsewhere.
TEST(EspeakPhonemizer, RealProgramSpeaksHindiSentencesAndKeepsEnglishWords) {
    auto made = make_espeak_phonemizer("espeak-ng");
    if (!made) GTEST_SKIP() << "espeak-ng is not installed";
    auto& phonemizer = *made.value();
    const auto out = phonemizer.to_ipa("hi", "नमस्ते। वोल्टेज और current का संबंध है।", std::stop_token{});
    ASSERT_TRUE(out.has_value());
    EXPECT_EQ(out->size(), 2U);  // two sentences
    for (const auto& line : *out) EXPECT_EQ(line.find('('), std::string::npos) << line;
    EXPECT_NE((*out)[0].find("nəmˈʌsteː"), std::string::npos);

    EXPECT_EQ(phonemizer.to_ipa("fr", "bonjour", std::stop_token{}).error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(phonemizer.to_ipa("hi", "   ", std::stop_token{}).error().code, ErrorCode::InvalidArgument);
    std::stop_source stop;
    stop.request_stop();
    EXPECT_EQ(phonemizer.to_ipa("hi", "नमस्ते", stop.get_token()).error().code, ErrorCode::Cancelled);
    // A text full of shell characters is data, not a command.
    const auto hostile = phonemizer.to_ipa("hi", "\"; touch /tmp/pwned; echo \" $(id) `id` | & >", std::stop_token{});
    (void)hostile;
    EXPECT_FALSE(std::filesystem::exists("/tmp/pwned"));
}
