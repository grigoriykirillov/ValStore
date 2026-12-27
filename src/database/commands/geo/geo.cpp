#include "distance_unit.hpp"
#include "search_parameters.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "database/commands/detail/helpers.hpp"
#include "database/commands/detail/registration.hpp"

namespace valstore::commands::detail {
namespace {

struct GeoAddCommand : Command<GeoAddCommand, parser::Parser> {
    static Reply Run(storage::Storage<>& storage, parser::Parser parser) {
        auto key = parser.next<std::string_view>();
        if (!key || !parser.has_more()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        using Index = storage::types::GeoSpatialIndex;
        using Longitude = Index::Longitude;
        using Latitude = Index::Latitude;

        std::vector<Index::GeoEntry> entries;
        entries.reserve(parser.remaining() / 3);
        while (parser.remaining() >= 3) {
            auto longitude = parser.next<double>();
            auto latitude = parser.next<double>();
            auto member = parser.next<std::string_view>();

            if (!longitude || !latitude || !member) {
                return Reply::Error{"Error: wrong number of arguments"};
            }

            if (!Longitude{*longitude}.is_valid() || !Latitude{*latitude}.is_valid()) {
                return Reply::Error{"Error: invalid longitude or latitude"};
            }
            entries.push_back({*member, Longitude{*longitude}, Latitude{*latitude}});
        }

        if (parser.has_more()) {
            return Reply::Error{"Error: wrong number of arguments for 'GEOADD'"};
        }

        return ModifyValue<Index>(storage, *key, [&](auto& geo) {
            int64_t added = 0;
            for (const auto& entry : entries) {
                added += geo.add(entry);
            }

            return Reply::Integer{added};
        });
    }
};

struct GeoDistCommand : ReadCommand<GeoDistCommand, parser::Parser> {
    static Reply Run(const storage::Storage<>& storage, parser::Parser parser) {
        auto key = parser.next<std::string_view>();
        auto from = parser.next<std::string_view>();
        auto to = parser.next<std::string_view>();

        if (!key || !from || !to) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        std::optional<DistanceUnit> unit;
        if (parser.has_more()) {
            auto name = parser.next_keyword();
            unit = DistanceUnit::Parse(*name);
            if (!unit) return Reply::Error{"Error: unsupported unit provided"};
        }

        if (parser.has_more()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto index_result = TryPeek<storage::types::GeoSpatialIndex>(storage, *key);
        if (!index_result) {
            return index_result.error();
        }

        if (!*index_result) {
            return Reply::Nil{};
        }

        auto distance = (*index_result)->distance(*from, *to);
        if (!distance) {
            return Reply::Nil{};
        }

        return Reply::Double{unit ? unit->from_meters(*distance) : *distance};
    }
};

struct GeoPosCommand : ReadCommand<GeoPosCommand, std::string_view, parser::StringArguments> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key, parser::StringArguments members) {
        if (members.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'GEOPOS'"};
        }

        auto index_result = TryPeek<storage::types::GeoSpatialIndex>(storage, key);
        if (!index_result) {
            return index_result.error();
        }

        std::vector<std::optional<std::string>> result;
        result.reserve(members.size());

        for (auto member : members) {
            auto position = *index_result ? (*index_result)->position(member) : std::nullopt;
            if (position) {
                result.emplace_back(std::to_string(position->longitude.value()) + " " +
                    std::to_string(position->latitude.value()));
            } else {
                result.emplace_back(std::nullopt);
            }
        }

        return Reply::Array{std::move(result)};
    }
};

struct GeoCoordsCommand : ReadCommand<GeoCoordsCommand, std::string_view, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key, std::string_view member) {
        auto index_result = TryPeek<storage::types::GeoSpatialIndex>(storage, key);
        if (!index_result) {
            return index_result.error();
        }

        auto position = *index_result ? (*index_result)->position(member) : std::nullopt;
        if (!position) {
            return Reply::Nil{};
        }

        return Reply::Coordinate{position->longitude.value(), position->latitude.value()};
    }
};

struct GeoKeysCommand : ReadCommand<GeoKeysCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto index_result = TryPeek<storage::types::GeoSpatialIndex>(storage, key);
        if (!index_result) {
            return index_result.error();
        }

        if (!*index_result) {
            return Reply::Array{};
        }

        return Reply::Array{(*index_result)->keys()};
    }
};

using GeoIndex = storage::types::GeoSpatialIndex;

std::expected<std::vector<GeoIndex::SearchResult>, Reply> Search(
    const storage::Storage<>& storage, std::string_view key, parser::Parser arguments)
{
    auto parameters = SearchParameters::Parse(arguments);
    if (!parameters) {
        return std::unexpected{std::move(parameters.error())};
    }

    auto index = TryPeek<GeoIndex>(storage, key);
    if (!index) {
        return std::unexpected{std::move(index.error())};
    }

    if (!*index) {
        return std::vector<GeoIndex::SearchResult>{};
    }

    return parameters->search(**index);
}

struct GeoSearchCommand : ReadCommand<GeoSearchCommand, parser::Parser> {
    static Reply Run(const storage::Storage<>& storage, parser::Parser parser) {
        auto key = parser.next<std::string_view>();
        if (!key) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto results = Search(storage, *key, parser);
        if (!results) {
            return results.error();
        }

        Reply::Array reply;
        reply.elements.reserve(results->size());
        for (auto& result : *results) {
            reply.elements.emplace_back(std::move(result.name));
        }

        return reply;
    }
};

struct GeoSearchStoreCommand : Command<GeoSearchStoreCommand, parser::Parser> {
    static Reply Run(storage::Storage<>& storage, parser::Parser parser) {
        auto destination = parser.next<std::string_view>();
        auto source = parser.next<std::string_view>();
        if (!destination || !source) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto results = Search(storage, *source, parser);
        if (!results) {
            return results.error();
        }
        if (results->empty()) {
            storage.erase(*destination);
            return Reply::Integer{0};
        }

        GeoIndex destination_index;
        for (const auto& result : *results) {
            destination_index.add(result.name, result.longitude, result.latitude);
        }

        if (!TrySet(storage, *destination, std::move(destination_index))) {
            return OutOfMemory();
        }

        return Reply::Integer{static_cast<int64_t>(results->size())};
    }
};

} // namespace

void RegisterGeoCommands(CommandRegistry& registry) {
    registry.add<GeoAddCommand>("GEOADD");
    registry.add<GeoDistCommand>("GEODIST");
    registry.add<GeoPosCommand>("GEOPOS");
    registry.add<GeoCoordsCommand>("GEOCOORDS");
    registry.add<GeoKeysCommand>("GEOKEYS");
    registry.add<GeoSearchCommand>("GEOSEARCH");
    registry.add<GeoSearchStoreCommand>("GEOSEARCHSTORE");
}

} // namespace valstore::commands::detail
