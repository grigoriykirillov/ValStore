#include "valstore/formatter.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <string_view>
#include <variant>

namespace valstore::formatter {
namespace {

std::string FormatInteger(int64_t value) {
    constexpr std::string_view prefix = "(integer) ";
    char buffer[32];
    std::ranges::copy(prefix, buffer);

    const auto result = std::to_chars(buffer + prefix.size(), std::end(buffer), value);
    return std::string(buffer, result.ptr);
}

std::string FormatArray(const Reply::Array& array) {
    if (array.elements.empty()) {
        return "(empty array)";
    }

    size_t content_size = 0;
    for (const auto& element : array.elements) {
        content_size += element ? element->size() + 2 : 5;
    }

    std::string result;
    result.reserve(content_size + array.elements.size() * 8);

    size_t index = 0;
    for (const auto& element : array.elements) {
        if (index != 0) {
            result += '\n';
        }

        char buffer[24];
        const auto number = std::to_chars(buffer, std::end(buffer), ++index);
        result.append(buffer, number.ptr);
        result += ") ";

        if (element) {
            result += '"';
            result += *element;
            result += '"';
        } else {
            result += "(nil)";
        }
    }

    return result;
}

std::string FormatString(std::string_view value) {
    std::string result;
    result.reserve(value.size() + 2);

    result += '"';
    result += value;
    result += '"';
    return result;
}

template <typename... Visitors>
struct Overload : Visitors... {
    using Visitors::operator()...;
};

} // namespace

std::string Format(const Reply& reply) {
    using std::string_literals::operator""s;

    return std::visit(Overload{
        [](Reply::Ok) { return "OK"s; },
        [](Reply::Nil) { return "(nil)"s; },
        [](Reply::Empty) { return "\r"s; },

        [](const Reply::Error& error) { return "(error) " + error.message; },
        [](Reply::Integer integer) { return FormatInteger(integer.value); },
        [](const Reply::String& string) { return FormatString(string.value); },
        [](const Reply::Array& array) { return FormatArray(array); },

        [](Reply::Bool boolean) { return boolean.value ? "(true)"s : "(false)"s; },
        [](Reply::Double number) { return std::format("{:.4g}", number.value); },
        [](Reply::Coordinate coordinate) {
            return std::format("({:.6g}, {:.6g})", coordinate.longitude, coordinate.latitude);
        },
        [](Reply::Ttl ttl) {
            return ttl.state == Reply::Ttl::State::Persistent ? "(no expiry)"s : "(no key)"s;
        }
    }, reply.value());
}

} // namespace valstore::formatter
