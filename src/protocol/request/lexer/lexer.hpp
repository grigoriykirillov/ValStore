#pragma once

#include <span>
#include <string_view>
#include <vector>

#include "protocol/request/lexer/token.hpp"

namespace valstore::parser::detail {

class Lexer {
public:
    [[nodiscard]] std::span<const Token> tokenize(std::string_view input) &;

private:
    std::vector<Token> tokens_;
    std::vector<char> decoded_;

    size_t read_quoted(std::string_view input, size_t start);
};

} // namespace valstore::parser::detail
