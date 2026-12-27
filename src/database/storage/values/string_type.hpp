#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace valstore::storage::types {

struct StringType final {
    constexpr StringType() = default;
    constexpr explicit StringType(std::string&& value) noexcept : data(std::move(value)) {}
    constexpr explicit StringType(const std::string& value) : data(value) {}

    constexpr size_t length() const noexcept {
        return data.length();
    }

    [[nodiscard]] constexpr bool empty() const noexcept {
        return data.empty();
    }

    constexpr void append(std::string_view suffix) {
        data.append(suffix);
    }

    std::string data;
};

constexpr size_t GetBytes(const StringType& string) noexcept {
    return sizeof(StringType) + string.data.capacity();
}

constexpr std::string_view GetTypeName(const StringType&) noexcept {
    return "string";
}

} // namespace valstore::storage::types
