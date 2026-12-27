#pragma once

#include <concepts>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "database/storage/values/geo/coordinates/coordinates.hpp"

namespace valstore::storage::types {

class GeoSpatialIndex final {
public:
    using Longitude = geo::Longitude;
    using Latitude = geo::Latitude;
    using Point = geo::Point;

    struct GeoEntry {
        std::string_view member;
        Longitude longitude;
        Latitude latitude;
    };

    struct SearchResult {
        std::string name;
        double distance_meters;
        Longitude longitude;
        Latitude latitude;
    };

    struct SearchStats {
        size_t candidates = 0;
    };

    GeoSpatialIndex();
    ~GeoSpatialIndex();
    GeoSpatialIndex(const GeoSpatialIndex& other);
    GeoSpatialIndex& operator=(const GeoSpatialIndex& other);
    GeoSpatialIndex(GeoSpatialIndex&&) noexcept;
    GeoSpatialIndex& operator=(GeoSpatialIndex&&) noexcept;

    [[nodiscard]] size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

    size_t add(const GeoEntry& entry);
    size_t add(std::string_view member, Longitude longitude, Latitude latitude) {
        return add(GeoEntry{member, longitude, latitude});
    }

    template <std::same_as<GeoEntry>... Entries>
    requires (sizeof...(Entries) >= 2)
    size_t add(const Entries&... entries) {
        size_t added = 0;
        ((added += add(entries)), ...);
        return added;
    }

    [[nodiscard]] std::vector<std::string> keys() const;
    [[nodiscard]] std::optional<Point> position(std::string_view member) const;
    [[nodiscard]] std::optional<double> distance(std::string_view from, std::string_view to) const;

    [[nodiscard]] std::vector<SearchResult>
    search(Longitude longitude, Latitude latitude, double radius_meters, bool ascending, size_t limit = 0,
        SearchStats* stats = nullptr) const;

    friend size_t GetBytes(const GeoSpatialIndex&) noexcept;

private:
    struct Data;

    std::unique_ptr<Data> data_;
};

constexpr std::string_view GetTypeName(const GeoSpatialIndex&) noexcept {
    return "geo";
}

} // namespace valstore::storage::types
