#include <gtest/gtest.h>

#include <expected>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "protocol/request/lexer/lexer.hpp"
#include "protocol/request/parser/parser.hpp"

namespace {

using valstore::parser::ParseError;
using valstore::parser::Parser;

class ParserTest : public testing::Test {
protected:
    valstore::parser::detail::Lexer lexer;
};

TEST_F(ParserTest, SequentialReadsConsumeTokensUntilExhaustion) {
    Parser parser{lexer.tokenize("GET 42 key")};
    EXPECT_TRUE(parser.has_more());
    EXPECT_EQ(parser.next().value(), "GET");
    EXPECT_EQ(parser.next().value(), "42");
    EXPECT_EQ(parser.remaining(), 1u);
    EXPECT_EQ(parser.next<std::string>().value(), "key");

    EXPECT_FALSE(parser.has_more());
    EXPECT_EQ(parser.next(), std::unexpected{ParseError::TooFewArguments});
    EXPECT_EQ(parser.next<std::string>(), std::unexpected{ParseError::TooFewArguments});
}

struct IntegerCase {
    const char* name;
    std::string_view input;
    std::expected<int, ParseError> expected;
};

class IntegerArgumentTest : public testing::TestWithParam<IntegerCase> {};

TEST_P(IntegerArgumentTest, ConsumesOnlyValidIntegers) {
    valstore::parser::detail::Lexer lexer;
    const auto& argument = GetParam();
    Parser parser{lexer.tokenize(argument.input)};
    const auto count = parser.remaining();

    EXPECT_EQ(parser.next<int>(), argument.expected);
    EXPECT_EQ(parser.remaining(), count - argument.expected.has_value());
}

INSTANTIATE_TEST_SUITE_P(Inputs, IntegerArgumentTest, testing::Values(
    IntegerCase{"Minimum", "-2147483648", std::numeric_limits<int>::min()},
    IntegerCase{"Maximum", "2147483647", std::numeric_limits<int>::max()},
    IntegerCase{"Missing", "", std::unexpected{ParseError::TooFewArguments}},
    IntegerCase{"Fraction", "3.14", std::unexpected{ParseError::WrongType}},
    IntegerCase{"Overflow", "2147483648", std::unexpected{ParseError::OutOfRange}},
    IntegerCase{"Underflow", "-2147483649", std::unexpected{ParseError::OutOfRange}}
), [](const auto& test) { return test.param.name; });

TEST_F(ParserTest, DoubleAcceptsBothNumericFormsAndRejectsWords) {
    Parser parser{lexer.tokenize("42 3.14 abc")};
    EXPECT_DOUBLE_EQ(parser.next<double>().value(), 42.0);
    EXPECT_DOUBLE_EQ(parser.next<double>().value(), 3.14);
    EXPECT_EQ(parser.next<double>(), std::unexpected{ParseError::WrongType});
}

TEST_F(ParserTest, DoubleRejectsOverflowAndUnderflowWithoutConsumingToken) {
    constexpr size_t digits = 400;
    const std::string input = std::string(digits, '9') + " 0." + std::string(digits, '0') + "1";
    Parser parser{lexer.tokenize(input)};

    EXPECT_EQ(parser.next<double>(), std::unexpected{ParseError::OutOfRange});
    ASSERT_EQ(parser.remaining(), 2u);
    ASSERT_TRUE(parser.next().has_value());
    EXPECT_EQ(parser.next<double>(), std::unexpected{ParseError::OutOfRange});
    EXPECT_EQ(parser.remaining(), 1u);
}

TEST_F(ParserTest, ParseTooFew) {
    Parser parser{lexer.tokenize("key")};
    EXPECT_EQ((parser.parse<std::string, int>()), std::unexpected{ParseError::TooFewArguments});
}

TEST_F(ParserTest, ParseInvalidType) {
    Parser parser{lexer.tokenize("key abc")};
    EXPECT_EQ((parser.parse<std::string, int>()), std::unexpected{ParseError::WrongType});
}

TEST_F(ParserTest, ParseVectorTailMultiple) {
    Parser parser{lexer.tokenize("key 1 2 3")};
    auto result = parser.parse<std::string, std::vector<int>>();
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(std::get<0>(*result), "key");
    EXPECT_EQ(std::get<1>(*result), (std::vector<int>{1, 2, 3}));
}

TEST_F(ParserTest, ParseVectorTailInvalidElement) {
    Parser parser{lexer.tokenize("key 1 abc 3")};
    auto result = parser.parse<std::string, std::vector<int>>();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result, std::unexpected{ParseError::WrongType});
}

TEST_F(ParserTest, TypedSignatureMixesBorrowedStringsAndNumbers) {
    Parser parser{lexer.tokenize(R"("list key" -1 5 a "b c")")};
    auto arguments = parser.parse<std::string_view, int, int, std::vector<std::string_view>>();
    ASSERT_TRUE(arguments);
    const auto& [key, start, end, values] = *arguments;
    EXPECT_EQ(key, "list key");
    EXPECT_EQ(start, -1);
    EXPECT_EQ(end, 5);
    EXPECT_EQ(values, (std::vector<std::string_view>{"a", "b c"}));
}

TEST_F(ParserTest, TypeMismatchDoesNotConsumeToken) {
    Parser parser{lexer.tokenize(R"("42" 1.5)")};
    EXPECT_EQ(parser.next<int>(), std::unexpected{ParseError::WrongType});
    EXPECT_EQ(parser.remaining(), 2u);
    EXPECT_EQ(parser.next<std::string_view>().value(), "42");
    EXPECT_EQ(parser.next<double>().value(), 1.5);
}

TEST_F(ParserTest, StringArgumentsPreserveTokenValues) {
    Parser parser{lexer.tokenize(R"(key "" 001 -1.50 "two words" "a\0b")")};
    auto result = parser.parse<std::string_view, valstore::parser::StringArguments>();
    ASSERT_TRUE(result);

    const auto& [key, values] = *result;
    EXPECT_EQ(key, "key");
    ASSERT_EQ(values.size(), 5u);
    EXPECT_EQ(values[0], "");
    EXPECT_EQ(values[1], "001");
    EXPECT_EQ(values[2], "-1.50");
    EXPECT_EQ(values[3], "two words");
    EXPECT_EQ(values[4], std::string_view("a\0b", 3));
    EXPECT_FALSE(parser.has_more());
}

TEST_F(ParserTest, StringArgumentsAllowEmptyTail) {
    Parser parser{lexer.tokenize("42")};
    auto result = parser.parse<int, valstore::parser::StringArguments>();
    ASSERT_TRUE(result);
    EXPECT_TRUE(std::get<1>(*result).empty());
}

TEST_F(ParserTest, EmptySignatureChecksArity) {
    Parser empty{lexer.tokenize("")};
    EXPECT_TRUE(empty.parse<>());

    Parser extra{lexer.tokenize("unexpected")};
    EXPECT_EQ(extra.parse<>(), std::unexpected{ParseError::TooManyArguments});
    EXPECT_EQ(extra.remaining(), 1u);
}

TEST(ProtocolKeywordTest, ConvertsOnlyAsciiLowercaseLetters) {
    std::string bytes;
    for (int value = 0; value < 256; ++value) {
        bytes += static_cast<char>(value);
    }

    auto expected = bytes;
    expected.replace('a', 26, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");

    valstore::parser::detail::ToUpper(bytes);
    EXPECT_EQ(bytes, expected);
}

} // namespace
