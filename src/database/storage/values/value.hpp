#pragma once

#include <concepts>
#include <cstddef>
#include <string_view>
#include <utility>
#include <variant>

#include "database/storage/values/geo/index/geo_index.hpp"
#include "database/storage/values/list_type.hpp"
#include "database/storage/values/set_type.hpp"
#include "database/storage/values/string_type.hpp"
#include "database/storage/values/concepts.hpp"

namespace valstore::storage {

namespace detail {

template <ValueRequirements... Types>
using ValueVariant = std::variant<Types...>;

} // namespace detail

using StorageValue = detail::ValueVariant<
    types::StringType,
    types::ListType,
    types::SetType,
    types::GeoSpatialIndex
>;

template <typename T>
concept StoredType = std::constructible_from<StorageValue, std::in_place_type_t<T>>;

inline std::string_view TypeName(const StorageValue& value) {
    return std::visit([](const auto& stored) { return GetTypeName(stored); }, value);
}

constexpr size_t Bytes(const StorageValue& value) {
    return std::visit([](const auto& stored) { return GetBytes(stored); }, value);
}

} // namespace valstore::storage
