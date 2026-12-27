#pragma once

#include <cstddef>
#include <expected>
#include <utility>
#include <vector>

#include "database/commands/geo/distance_unit.hpp"
#include "database/storage/values/geo/index/geo_index.hpp"
#include "protocol/request/parser/parser.hpp"
#include "valstore/reply.hpp"

namespace valstore::commands::detail {

class SearchParameters {
    using Index = storage::types::GeoSpatialIndex;

public:
    static std::expected<SearchParameters, Reply> parse(parser::Parser arguments) {
        auto origin = parse_origin(arguments);
        if (!origin) {
            return std::unexpected{std::move(origin.error())};
        }

        auto radius = parse_radius(arguments);
        if (!radius) {
            return std::unexpected{std::move(radius.error())};
        }

        SearchParameters parameters{*origin, *radius};
        auto options = parameters.parse_options(arguments);
        if (!options) {
            return std::unexpected{std::move(options.error())};
        }

        return parameters;
    }

    [[nodiscard]] std::vector<Index::SearchResult> search(const Index& index) const {
        return index.search(origin_.longitude, origin_.latitude, radius_meters_, ascending_, limit_);
    }

private:
    Index::Point origin_;
    double radius_meters_;
    bool ascending_ = true;
    size_t limit_ = 0;

    SearchParameters(Index::Point origin, double radius_meters)
        : origin_(origin), radius_meters_(radius_meters) {}

    static std::expected<Index::Point, Reply> parse_origin(parser::Parser& arguments) {
        auto origin = arguments.next_keyword();
        if (!origin) {
            return std::unexpected{Reply::Error{"Error: wrong number of arguments"}};
        }
        if (*origin != "FROMLONLAT") {
            return std::unexpected{Reply::Error{"Error: syntax error: only FROMLONLAT is supported"}};
        }

        auto longitude = arguments.next<double>();
        auto latitude = arguments.next<double>();
        if (!longitude || !latitude) {
            return std::unexpected{Reply::Error{"Error: wrong number of arguments"}};
        }

        Index::Point point{Index::Longitude{*longitude}, Index::Latitude{*latitude}};
        if (!point.longitude.is_valid() || !point.latitude.is_valid()) {
            return std::unexpected{Reply::Error{"Error: invalid longitude or latitude"}};
        }

        return point;
    }

    static std::expected<double, Reply> parse_radius(parser::Parser& arguments) {
        auto shape = arguments.next_keyword();
        if (!shape) {
            return std::unexpected{Reply::Error{"Error: wrong number of arguments"}};
        }
        if (*shape != "BYRADIUS") {
            return std::unexpected{Reply::Error{"Error: syntax error: only BYRADIUS is supported"}};
        }

        auto radius = arguments.next<double>();
        auto unit_name = arguments.next_keyword();
        if (!radius || !unit_name) {
            return std::unexpected{Reply::Error{"Error: wrong number of arguments"}};
        }
        if (*radius < 0) {
            return std::unexpected{Reply::Error{"Error: radius must be non-negative"}};
        }

        const auto unit = DistanceUnit::parse(*unit_name);
        if (!unit) {
            return std::unexpected{Reply::Error{"Error: unsupported unit"}};
        }

        return unit->to_meters(*radius);
    }

    std::expected<void, Reply> parse_options(parser::Parser& arguments) {
        while (arguments.has_more()) {
            auto option = arguments.next_keyword();
            if (*option == "ASC") {
                ascending_ = true;
            } else if (*option == "DESC") {
                ascending_ = false;
            } else if (*option == "COUNT") {
                auto count = arguments.next<int>();
                if (!count || *count <= 0) {
                    return std::unexpected{Reply::Error{"Error: COUNT must be a positive integer"}};
                }
                limit_ = static_cast<size_t>(*count);
            } else {
                return std::unexpected{Reply::Error{"Error: syntax error"}};
            }
        }

        return {};
    }
};

} // namespace valstore::commands::detail
