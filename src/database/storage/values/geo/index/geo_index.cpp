#include "geo_index.hpp"
#include "detail/quad_tree.hpp"
#include "detail/search_matches.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "containers/hash_map/hashmap.hpp"

namespace valstore::storage::types {
namespace {

constexpr double kEarthRadius = 6372.8e3;
constexpr double kDegreesToRadians = std::numbers::pi / 180.0;

double Distance(geo::Point from, geo::Point to, double source_cosine) {
    const double destination_latitude = to.latitude.value() * kDegreesToRadians;
    const double longitude_delta = to.longitude.value() - from.longitude.value();
    const double latitude_sine = std::sin((to.latitude.value() - from.latitude.value()) * kDegreesToRadians / 2);
    const double longitude_sine = std::abs(longitude_delta) == 360
        ? 0.0 : std::sin(longitude_delta * kDegreesToRadians / 2);

    const double haversine = latitude_sine * latitude_sine
        + source_cosine * std::cos(destination_latitude) * longitude_sine * longitude_sine;
    return kEarthRadius * 2.0 * std::asin(std::sqrt(std::clamp(haversine, 0.0, 1.0)));
}

geo::detail::Bounds SearchBounds(geo::Point center, double radius_meters, double latitude_cosine) {
    constexpr double kPadding = 1e-9;
    const double angle = radius_meters / kEarthRadius;
    const double latitude = center.latitude.value();
    const double delta = angle / kDegreesToRadians + kPadding;
    double half_width = 180;
    if (std::abs(latitude) + delta < 90) {
        const double ratio = std::sin(angle) / latitude_cosine;
        half_width = std::asin(std::min(1.0, ratio)) / kDegreesToRadians + kPadding;
    }

    return {center, half_width, latitude - delta, latitude + delta, latitude_cosine};
}

} // namespace

struct GeoSpatialIndex::Data {
    hashmap::HashMap<std::string, geo::detail::QuadTree::Id> ids;
    std::vector<std::string> names;
    geo::detail::QuadTree tree;
    size_t name_bytes = 0;
};

GeoSpatialIndex::GeoSpatialIndex() = default;
GeoSpatialIndex::~GeoSpatialIndex() = default;
GeoSpatialIndex::GeoSpatialIndex(GeoSpatialIndex&&) noexcept = default;
GeoSpatialIndex& GeoSpatialIndex::operator=(GeoSpatialIndex&&) noexcept = default;

GeoSpatialIndex::GeoSpatialIndex(const GeoSpatialIndex& other)
    : data_(other.data_ ? std::make_unique<Data>(*other.data_) : nullptr)
{}

GeoSpatialIndex& GeoSpatialIndex::operator=(const GeoSpatialIndex& other) {
    if (this != &other) {
        *this = GeoSpatialIndex{other};
    }

    return *this;
}

size_t GeoSpatialIndex::size() const noexcept {
    return data_ ? data_->names.size() : 0;
}

size_t GeoSpatialIndex::add(const GeoEntry& entry) {
    if (!data_) {
        data_ = std::make_unique<Data>();
    }
    const Point point{entry.longitude, entry.latitude};
    auto position_iterator = data_->ids.find(entry.member);
    if (position_iterator != data_->ids.end()) {
        data_->tree.update(position_iterator->second, point);
        return 0;
    }

    const auto id = data_->tree.insert(point);
    data_->names.emplace_back(entry.member);
    data_->ids.emplace(data_->names.back(), id);
    data_->name_bytes += entry.member.size() + 1;
    return 1;
}

std::vector<std::string> GeoSpatialIndex::keys() const {
    std::vector<std::string> result;
    if (data_) {
        result.reserve(size());
        for (const auto& [name, id] : data_->ids) {
            result.push_back(name);
        }
    }

    return result;
}

std::optional<geo::Point> GeoSpatialIndex::position(std::string_view member) const {
    if (!data_) return std::nullopt;
    auto position_iterator = data_->ids.find(member);
    if (position_iterator == data_->ids.end()) return std::nullopt;
    return data_->tree.at(position_iterator->second);
}

std::optional<double> GeoSpatialIndex::distance(std::string_view from, std::string_view to) const {
    const auto source = position(from);
    const auto destination = position(to);
    if (!source || !destination) return std::nullopt;

    return Distance(*source, *destination, std::cos(source->latitude.value() * kDegreesToRadians));
}

std::vector<GeoSpatialIndex::SearchResult>
GeoSpatialIndex::search(Longitude longitude, Latitude latitude, double radius_meters, bool ascending,
    size_t limit, SearchStats* stats) const
{
    if (stats) stats->candidates = 0;
    if (empty() || radius_meters < 0 || std::isnan(radius_meters)) return {};

    const Point center{longitude, latitude};
    const double source_cosine = std::cos(latitude.value() * kDegreesToRadians);
    auto bounds = SearchBounds(center, radius_meters, source_cosine);
    bounds.farthest_first = !ascending && limit;

    geo::detail::SearchMatches matches{ascending, limit};
    size_t candidates = 0;

    data_->tree.visit_candidates(bounds, [&](auto id, Point point) {
        ++candidates;
        const double distance = Distance(center, point, source_cosine);
        if (distance > radius_meters) return;

        matches.add(id, distance);
        if (!matches.full()) return;

        constexpr double kShrinkThreshold = 0.75;
        constexpr double kAngularPadding = 1e-5;
        if (!ascending) {
            const double degrees = matches.worst_distance() / (kEarthRadius * kDegreesToRadians);
            bounds.inner_angle = std::max(0.0, degrees - kAngularPadding);
        } else if (matches.worst_distance() < radius_meters * kShrinkThreshold) {
            radius_meters = matches.worst_distance();
            bounds = SearchBounds(center, radius_meters, source_cosine);
        }
    });

    if (stats) stats->candidates = candidates;

    const auto ordered = std::move(matches).finish();
    std::vector<SearchResult> results;
    results.reserve(ordered.size());
    for (const auto& [id, distance] : ordered) {
        auto point = data_->tree.at(id);
        results.push_back({data_->names[id], distance, point.longitude, point.latitude});
    }

    return results;
}

size_t GetBytes(const GeoSpatialIndex& index) noexcept {
    if (!index.data_) return sizeof(index);
    const auto& data = *index.data_;
    return sizeof(index) + sizeof(data) + data.tree.bytes() + 2 * data.name_bytes
        + data.ids.capacity() * sizeof(decltype(data.ids)::value_type)
        + data.names.size() * sizeof(std::string);
}

} // namespace valstore::storage::types
