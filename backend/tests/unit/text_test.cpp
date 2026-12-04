#include "util/text.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace std::string_view_literals;
namespace text = podclass::text;
using Views = std::vector<std::string_view>;

TEST(Trim, RemovesSurroundingWhitespaceOnly) {
    EXPECT_EQ(text::trim("  hello world \n"), "hello world");
    EXPECT_EQ(text::trim("\t\r\n "), "");
    EXPECT_EQ(text::trim(""), "");
    EXPECT_EQ(text::trim("x"), "x");
}

TEST(Trim, ReturnsAViewIntoTheOriginalNotACopy) {
    const std::string source = "  segment  ";
    const std::string_view view = text::trim(source);
    // Same memory, two characters in: proof that nothing was copied.
    EXPECT_EQ(view.data(), source.data() + 2);
}

TEST(SplitSentences, SplitsEnglishOnTerminators) {
    EXPECT_EQ(text::split_sentences("Force is mass times acceleration. Units? Newtons!"),
              (Views{"Force is mass times acceleration.", "Units?", "Newtons!"}));
}

TEST(SplitSentences, DoesNotSplitDecimalsOrInsideTokens) {
    EXPECT_EQ(text::split_sentences("Pi is about 3.14 here. Next."),
              (Views{"Pi is about 3.14 here.", "Next."}));
}

TEST(SplitSentences, KeepsRunsOfPunctuationTogether) {
    EXPECT_EQ(text::split_sentences("Really?! Yes... Done"), (Views{"Really?!", "Yes...", "Done"}));
}

TEST(SplitSentences, SplitsHindiOnDanda) {
    // "Force is mass times acceleration। Its unit is the newton।" in Hindi.
    const std::string hindi =
        "\xE0\xA4\xAC\xE0\xA4\xB2 \xE0\xA4\xA6\xE0\xA5\x8D\xE0\xA4\xB0\xE0\xA4\xB5\xE0\xA5\x8D"
        "\xE0\xA4\xAF\xE0\xA4\xAE\xE0\xA4\xBE\xE0\xA4\xA8 \xE0\xA4\x97\xE0\xA5\x81\xE0\xA4\xA3"
        "\xE0\xA4\xBE \xE0\xA4\xA4\xE0\xA5\x8D\xE0\xA4\xB5\xE0\xA4\xB0\xE0\xA4\xA3 "
        "\xE0\xA4\xB9\xE0\xA5\x88\xE0\xA5\xA4 "
        "\xE0\xA4\x87\xE0\xA4\xB8\xE0\xA4\x95\xE0\xA5\x80 \xE0\xA4\x87\xE0\xA4\x95\xE0\xA4\xBE"
        "\xE0\xA4\x88 \xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xAF\xE0\xA5\x82\xE0\xA4\x9F\xE0\xA4\xA8 "
        "\xE0\xA4\xB9\xE0\xA5\x88\xE0\xA5\xA4";
    const auto sentences = text::split_sentences(hindi);
    ASSERT_EQ(sentences.size(), 2U);
    EXPECT_TRUE(sentences[0].ends_with("\xE0\xA5\xA4"sv));  // ends with the danda
    EXPECT_TRUE(sentences[1].ends_with("\xE0\xA5\xA4"sv));
}

TEST(SplitSentences, HandlesHinglishMixingBothTerminators) {
    EXPECT_EQ(text::split_sentences("Force ka unit newton hai\xE0\xA5\xA4 Simple? Haan."),
              (Views{"Force ka unit newton hai\xE0\xA5\xA4", "Simple?", "Haan."}));
}

TEST(SplitSentences, TrailingTextWithoutTerminatorIsKept) {
    EXPECT_EQ(text::split_sentences("First. second part"), (Views{"First.", "second part"}));
}

TEST(SplitSentences, EmptyAndWhitespaceGiveNothing) {
    EXPECT_TRUE(text::split_sentences("").empty());
    EXPECT_TRUE(text::split_sentences("   \n ").empty());
}

TEST(CountWords, CountsWhitespaceSeparatedWords) {
    EXPECT_EQ(text::count_words("  F = m a \n"), 4U);
    EXPECT_EQ(text::count_words(""), 0U);
}

}  // namespace
