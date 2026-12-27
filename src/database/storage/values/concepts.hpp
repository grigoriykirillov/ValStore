#pragma once

#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

namespace valstore::storage {

template <typename Range>
concept StringInputRange = std::ranges::input_range<Range>
    && std::convertible_to<std::ranges::range_reference_t<Range>, std::string_view>;

template <typename Range>
concept StringRange = StringInputRange<Range> && std::ranges::forward_range<Range>;

template <typename Element>
concept StringResultElement = std::same_as<Element, std::string> || std::same_as<Element, std::optional<std::string>>;

namespace detail {

template <typename T>
concept ValueRequirements = std::default_initializable<T> && std::copyable<T> &&
    requires(const T& value) {
        { value.empty() } -> std::same_as<bool>;
        { GetBytes(value) } noexcept -> std::same_as<size_t>;
        { GetTypeName(value) } noexcept -> std::same_as<std::string_view>;
    };

} // namespace detail

} // namespace valstore::storage
