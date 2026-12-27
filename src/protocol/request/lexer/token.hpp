#pragma once

#include <string_view>

namespace valstore::parser::detail {

enum class TokenType { Word, QuotedString, Integer, Float };

class Token {
public:
    constexpr Token(std::string_view value, TokenType type = TokenType::Word)
        : value_(value), type_(type)
    {}

    [[nodiscard]] constexpr std::string_view value() const noexcept { return value_; }
    [[nodiscard]] constexpr TokenType type() const noexcept { return type_; }
    [[nodiscard]] constexpr bool is_quoted() const noexcept { return type_ == TokenType::QuotedString; }
    [[nodiscard]] constexpr bool is_numeric() const noexcept {
        return type_ == TokenType::Integer || type_ == TokenType::Float;
    }

private:
    std::string_view value_;
    TokenType type_;
};

constexpr std::string_view ToString(TokenType type) noexcept {
    switch (type) {
        case TokenType::Word: return "word";
        case TokenType::QuotedString: return "quoted_string";
        case TokenType::Integer: return "integer";
        case TokenType::Float: return "float";
    }

    return "unknown";
}

} // namespace valstore::parser::detail
