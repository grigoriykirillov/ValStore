#pragma once

#include "latitude.hpp"
#include "longitude.hpp"

namespace valstore::storage::types::geo {

struct Point {
    Longitude longitude;
    Latitude latitude;
};

constexpr Latitude::operator Longitude() const noexcept {
    return Longitude{value_};
}

constexpr Longitude::operator Latitude() const noexcept {
    return Latitude{value_};
}

} // namespace valstore::storage::types::geo
