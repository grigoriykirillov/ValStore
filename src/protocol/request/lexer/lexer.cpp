#include "protocol/request/lexer/lexer.hpp"

#include "protocol/request/lexer/token_boundary.hpp"

namespace valstore::parser::detail {
namespace {

constexpr bool IsDigit(char character) noexcept {
    return character >= '0' && character <= '9';
}

TokenType Classify(std::string_view word) {
    if (word.starts_with('-')) {
        word.remove_prefix(1);
    }
    if (word.empty() || !IsDigit(word.front())) {
        return TokenType::Word;
    }

    size_t position = 1;
    while (position < word.size() && IsDigit(word[position])) ++position;
    if (position == word.size()) {
        return TokenType::Integer;
    }

    if (word[position] != '.' || position + 1 == word.size()) {
        return TokenType::Word;
    }

    ++position;
    while (position < word.size() && IsDigit(word[position])) ++position;

    return position == word.size() ? TokenType::Float : TokenType::Word;
}

constexpr char Unescape(char character) noexcept {
    switch (character) {
        case 'n': return '\n';
        case 't': return '\t';
        case 'r': return '\r';
        case '0': return '\0';
        default: return character;
    }
}

} // namespace

std::span<const Token> Lexer::tokenize(std::string_view input) & {
    tokens_.clear();
    decoded_.clear();

    size_t position = 0;
    while (position < input.size()) {
        if (IsSpace(input[position])) {
            ++position;
        } else if (input[position] == '"') {
            position = read_quoted(input, position + 1);
        } else {
            const size_t start = position;
            position = FindBoundary<TokenBoundary::Space>(input, position + 1);

            auto word = input.substr(start, position - start);
            tokens_.emplace_back(word, Classify(word));
        }
    }

    return tokens_;
}

size_t Lexer::read_quoted(std::string_view input, size_t start) {
    size_t position = FindBoundary<TokenBoundary::QuoteOrEscape>(input, start);

    auto prefix = input.substr(start, position - start);
    if (position < input.size() && input[position] == '\\') {
        decoded_.reserve(input.size());
        const size_t offset = decoded_.size();
        decoded_.insert(decoded_.end(), prefix.begin(), prefix.end());

        while (position < input.size() && input[position] != '"') {
            char character = input[position++];
            if (character == '\\') {
                if (position == input.size()) break;
                character = Unescape(input[position++]);
            }

            decoded_.push_back(character);
        }

        prefix = {decoded_.data() + offset, decoded_.size() - offset};
    }

    tokens_.emplace_back(prefix, TokenType::QuotedString);
    return position < input.size() ? position + 1 : position;
}

} // namespace valstore::parser::detail
