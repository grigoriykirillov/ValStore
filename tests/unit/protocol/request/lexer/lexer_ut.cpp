#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "protocol/request/lexer/lexer.hpp"
#include "protocol/request/lexer/token.hpp"

namespace {

using valstore::parser::detail::Lexer;
using valstore::parser::detail::TokenType;

class LexerTest : public testing::Test {
protected:
    Lexer lexer;
    auto lex(std::string_view input) { return lexer.tokenize(input); }
};

TEST_F(LexerTest, IgnoresEmptyAndWhitespaceOnlyLines) {
    EXPECT_TRUE(lex("").empty());
    EXPECT_TRUE(lex("  \t  ").empty());
}

TEST_F(LexerTest, ClassifiesNumbersAndBorrowsUnquotedInput) {
    const std::string input = "SET key   -1 -2.5 3. - -hello";
    const auto tokens = lex(input);
    ASSERT_EQ(tokens.size(), 7u);
    EXPECT_EQ(tokens[1].value().data(), input.data() + 4);
    EXPECT_EQ(tokens[2].type(), TokenType::Integer);
    EXPECT_EQ(tokens[3].type(), TokenType::Float);

    for (size_t index = 4; index < tokens.size(); ++index) {
        EXPECT_EQ(tokens[index].type(), TokenType::Word) << tokens[index].value();
    }
}

TEST_F(LexerTest, QuotedFieldsPreserveWhitespaceAndDecodeEscapes) {
    const auto tokens = lex(R"(SET "a b" "" "a\n\t\r\"\\b" "unclosed)");
    ASSERT_EQ(tokens.size(), 5u);
    EXPECT_EQ(tokens[1].type(), TokenType::QuotedString);
    EXPECT_EQ(tokens[1].value(), "a b");
    EXPECT_EQ(tokens[2].value(), "");
    EXPECT_EQ(tokens[3].value(), "a\n\t\r\"\\b");
    EXPECT_EQ(tokens[4].value(), "unclosed");
}

TEST_F(LexerTest, EscapedFieldsSurviveFurtherDecoding) {
    auto tokens = lex(R"(SET "a\tb" "longer than a short string\nwith a newline" "x\0y")");
    ASSERT_EQ(tokens.size(), 4u);
    EXPECT_EQ(tokens[1].value(), "a\tb");
    EXPECT_EQ(tokens[2].value(), "longer than a short string\nwith a newline");
    EXPECT_EQ(tokens[3].value(), (std::string_view{"x\0y", 3}));
    auto next = lex(R"(GET "c\td")");
    ASSERT_EQ(next.size(), 2u);
    EXPECT_EQ(next[1].value(), "c\td");
}

TEST_F(LexerTest, WordSeparatorsAtEveryBlockPosition) {
    for (size_t position = 16; position < 32; ++position) {
        const std::string prefix(position, 'a');
        const std::string suffix(18, 'b');

        for (int byte = 0; byte < 256; ++byte) {
            const char character = static_cast<char>(byte);
            const auto input = prefix + character + suffix;
            const auto tokens = lex(input);

            if (std::string_view{" \t\n\v\f\r"}.contains(character)) {
                ASSERT_EQ(tokens.size(), 2u);
                EXPECT_EQ(tokens[0].value(), prefix);
                EXPECT_EQ(tokens[1].value(), suffix);
            } else {
                ASSERT_EQ(tokens.size(), 1u);
                EXPECT_EQ(tokens[0].value(), input);
            }
        }
    }
}

TEST_F(LexerTest, QuotesAndEscapesAtEveryBlockPosition) {
    for (size_t length = 0; length <= 64; ++length) {
        const std::string prefix(length, 'a');
        const auto input = '"' + prefix + "\" \"" + prefix + "\\nend\" trailing argument";
        const auto tokens = lex(input);

        ASSERT_EQ(tokens.size(), 4u);
        EXPECT_EQ(tokens[0].type(), TokenType::QuotedString);
        EXPECT_EQ(tokens[0].value(), prefix);
        EXPECT_EQ(tokens[1].type(), TokenType::QuotedString);
        EXPECT_EQ(tokens[1].value(), prefix + "\nend");
        EXPECT_EQ(tokens[2].value(), "trailing");
        EXPECT_EQ(tokens[3].value(), "argument");
    }
}

TEST_F(LexerTest, UnalignedWordAtEndOfInput) {
    const std::string input(96, 'x');
    for (size_t offset = 0; offset < 16; ++offset) {
        for (size_t length = 1; length <= 65; ++length) {
            const auto word = std::string_view{input}.substr(offset, length);
            const auto tokens = lex(word);

            ASSERT_EQ(tokens.size(), 1u);
            EXPECT_EQ(tokens[0].value(), word);
        }
    }
}

} // namespace
