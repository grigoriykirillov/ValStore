#pragma once

#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace valstore::commands {

class Reply {
public:
    struct Ok {};
    struct Nil {};
    struct Empty {};
    struct Error { std::string message; };
    struct Integer { int64_t value; };
    struct String { std::string value; };
    struct Bool { bool value; };
    struct Double { double value; };
    struct Coordinate { double longitude; double latitude; };

    struct Array {
        using Element = std::optional<std::string>;

        std::vector<Element> elements;

        Array() = default;

        Array(std::initializer_list<std::string> strings)
            : elements(strings.begin(), strings.end()) {}

        explicit Array(std::vector<std::string> strings) {
            elements.reserve(strings.size());
            for (auto& string : strings) {
                elements.emplace_back(std::move(string));
            }
        }

        explicit Array(std::vector<Element> values) : elements(std::move(values)) {}
    };

    struct Ttl {
        enum class State { Persistent, Missing };
        State state;
    };

    using Value = std::variant<Ok, Nil, Error, Integer, String, Array, Bool, Double, Coordinate, Ttl, Empty>;

    template <typename T>
        requires std::constructible_from<Value, T>
    Reply(T&& value) : value_(std::forward<T>(value)) {}

    template <typename T>
    [[nodiscard]] bool is() const noexcept {
        return std::holds_alternative<T>(value_);
    }

    template <typename T>
    [[nodiscard]] const T* get_if() const & noexcept {
        return std::get_if<T>(&value_);
    }

    template <typename T>
    const T* get_if() const && = delete;

    [[nodiscard]] const Value& value() const & noexcept { return value_; }
    [[nodiscard]] Value value() && noexcept { return std::move(value_); }
    const Value& value() const && = delete;

private:
    Value value_;
};

} // namespace valstore::commands

namespace valstore {
using commands::Reply;
} // namespace valstore
