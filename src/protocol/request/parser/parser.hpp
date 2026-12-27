#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <expected>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "protocol/request/parser/parse_error.hpp"
#include "protocol/request/lexer/token.hpp"

namespace valstore::parser {

namespace detail {

inline void ToUpper(std::string& text) noexcept {
    for (char& character : text) {
        if (character >= 'a' && character <= 'z') {
            character -= 'a' - 'A';
        }
    }
}

struct TokenValue {
    constexpr std::string_view operator()(const Token& token) const noexcept {
        return token.value();
    }
};

} // namespace detail

using StringArguments = std::ranges::transform_view<std::span<const detail::Token>, detail::TokenValue>;

namespace detail {

template <typename T>
inline constexpr bool is_variadic = std::same_as<T, StringArguments>;

template <typename T>
inline constexpr bool is_variadic<std::vector<T>> = true;

template <typename T>
concept Scalar = std::same_as<T, std::string> || std::same_as<T, std::string_view>
    || std::same_as<T, int> || std::same_as<T, double>;

template <Scalar T>
std::expected<T, ParseError> Convert(Token token) {
    const auto text = token.value();
    if constexpr (std::same_as<T, std::string> || std::same_as<T, std::string_view>) {
        return T{text};
    } else {
        if (!token.is_numeric() || (std::same_as<T, int> && token.type() != TokenType::Integer)) {
            return std::unexpected{ParseError::WrongType};
        }

        T result;
        const auto end = text.data() + text.size();
        auto [position, error] = std::from_chars(text.data(), end, result);
        if (error == std::errc::result_out_of_range) {
            return std::unexpected{ParseError::OutOfRange};
        }
        if (error != std::errc{} || position != end) {
            return std::unexpected{ParseError::WrongType};
        }

        return result;
    }
}

} // namespace detail

class Parser {
public:
    explicit Parser(std::span<const detail::Token> tokens) : tokens_(tokens) {}

    [[nodiscard]] bool has_more() const noexcept { return !tokens_.empty(); }
    [[nodiscard]] size_t remaining() const noexcept { return tokens_.size(); }

    template <detail::Scalar T = std::string>
    std::expected<T, ParseError> next() {
        if (!has_more()) {
            return std::unexpected{ParseError::TooFewArguments};
        }

        auto result = detail::Convert<T>(tokens_.front());
        if (result) {
            tokens_ = tokens_.subspan(1);
        }

        return result;
    }

    [[nodiscard]] std::expected<std::string, ParseError> next_keyword() {
        auto keyword = next();
        if (keyword) {
            detail::ToUpper(*keyword);
        }

        return keyword;
    }

    template <typename... Args>
    std::expected<std::tuple<Args...>, ParseError> parse() {
        using Tuple = std::tuple<Args...>;
        constexpr size_t count = sizeof...(Args);
        constexpr std::array<bool, count> variadic{detail::is_variadic<Args>...};
        constexpr bool has_variadic_tail = count != 0 && variadic.back();
        static_assert((size_t{0} + ... + detail::is_variadic<Args>) == size_t{has_variadic_tail},
                      "Only the last argument may be variadic");

        if (remaining() < count - has_variadic_tail) {
            return std::unexpected{ParseError::TooFewArguments};
        }
        if (!has_variadic_tail && remaining() > count) {
            return std::unexpected{ParseError::TooManyArguments};
        }

        Tuple arguments;
        std::expected<void, ParseError> status;
        auto read_one = [&](auto& value) {
            status = read(value);
            return status.has_value();
        };
        bool parsed = std::apply([&](auto&... values) {
            return (read_one(values) && ...);
        }, arguments);
        if (!parsed) {
            return std::unexpected{status.error()};
        }

        return arguments;
    }

private:
    std::span<const detail::Token> tokens_;

    template <detail::Scalar T>
    std::expected<void, ParseError> read(T& value) {
        auto result = next<T>();
        if (!result) {
            return std::unexpected{result.error()};
        }
        value = std::move(*result);
        return {};
    }

    std::expected<void, ParseError> read(StringArguments& values) {
        values = StringArguments{tokens_, detail::TokenValue{}};
        tokens_ = {};

        return {};
    }

    template <detail::Scalar T>
    std::expected<void, ParseError> read(std::vector<T>& values) {
        values.reserve(remaining());
        while (has_more()) {
            auto result = next<T>();
            if (!result) {
                return std::unexpected{result.error()};
            }
            values.push_back(std::move(*result));
        }

        return {};
    }
};

} // namespace valstore::parser
