#pragma once

#include <concepts>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "valstore/reply.hpp"
#include "protocol/request/parser/parse_error.hpp"
#include "protocol/request/parser/parser.hpp"
#include "database/storage/storage.hpp"

namespace valstore::commands {

namespace detail {

constexpr std::string_view ParseErrorMessage(parser::ParseError error) noexcept {
    using parser::ParseError;

    switch (error) {
        case ParseError::TooFewArguments:
        case ParseError::TooManyArguments:
            return "Error: wrong number of arguments";

        case ParseError::WrongType:
            return "Error: value has invalid type";

        case ParseError::OutOfRange:
            return "Error: out of range";
    }

    std::unreachable();
}

template <typename Derived, typename Store, typename... Args>
struct TypedCommand {
    static constexpr bool kReadOnly = std::is_const_v<Store>;

    static Reply Execute(storage::Storage<>& database, parser::Parser parser) {
        Store& storage = database;

        if constexpr (std::same_as<std::tuple<Args...>, std::tuple<parser::Parser>>) {
            return Derived::Run(storage, parser);
        } else {
            auto arguments = parser.parse<Args...>();

            if (!arguments) {
                return Reply::Error{std::string{detail::ParseErrorMessage(arguments.error())}};
            }

            return std::apply(
                [&](auto&&... argument) {
                    return Derived::Run(storage, std::forward<decltype(argument)>(argument)...);
                },
                std::move(*arguments)
            );
        }
    }
};

} // namespace detail

template <typename Derived, typename... Args>
using Command = detail::TypedCommand<Derived, storage::Storage<>, Args...>;

template <typename Derived, typename... Args>
using ReadCommand = detail::TypedCommand<Derived, const storage::Storage<>, Args...>;

} // namespace valstore::commands
