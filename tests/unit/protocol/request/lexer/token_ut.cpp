#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "protocol/request/lexer/token.hpp"

namespace {

using valstore::parser::detail::Token;
using valstore::parser::detail::TokenType;
using valstore::parser::detail::ToString;

TEST(TokenTest, ClassificationAgreesWithTypeNames) {
    struct Classification {
        TokenType type;
        std::string_view name;
        bool quoted;
        bool numeric;
    };

    for (const auto& [type, name, quoted, numeric] : {
        Classification{TokenType::Word, "word", false, false},
        Classification{TokenType::QuotedString, "quoted_string", true, false},
        Classification{TokenType::Integer, "integer", false, true},
        Classification{TokenType::Float, "float", false, true}
    }) {
        SCOPED_TRACE(std::string{name});
        const Token token{"1", type};
        EXPECT_EQ(ToString(type), name);
        EXPECT_EQ(token.is_quoted(), quoted);
        EXPECT_EQ(token.is_numeric(), numeric);
    }
}

} // namespace
