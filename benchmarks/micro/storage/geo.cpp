#include <benchmark/benchmark.h>

#include <algorithm>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "database/storage/values/geo/index/geo_index.hpp"

namespace {

using Index = valstore::storage::types::GeoSpatialIndex;
using Point = Index::Point;

constexpr Point kCenter{Index::Longitude{30.31}, Index::Latitude{59.93}};

struct Location {
    std::string name;
    Point point;
};

std::vector<Location> Locations(size_t count, bool clustered) {
    std::mt19937 random{2026};
    std::uniform_real_distribution<double> offset{-1, 1};
    std::vector<Location> locations;
    locations.reserve(count);

    for (size_t index = 0; index < count; ++index) {
        const double longitude = clustered ? kCenter.longitude.value() + offset(random) * 0.1 : offset(random) * 180;
        const double latitude = clustered ? kCenter.latitude.value() + offset(random) * 0.1 : offset(random) * 85;
        locations.push_back({std::to_string(index), {Index::Longitude{longitude}, Index::Latitude{latitude}}});
    }
    locations.front().point = kCenter;

    return locations;
}

void Populate(Index& index, const std::vector<Location>& locations) {
    for (const auto& [name, point] : locations) {
        index.add(name, point.longitude, point.latitude);
    }
}

void Insert(benchmark::State& state) {
    const auto locations = Locations(state.range(0), state.range(1));
    Index index;

    for (auto _ : state) {
        state.PauseTiming();
        index = Index{};
        state.ResumeTiming();

        Populate(index, locations);
        benchmark::DoNotOptimize(index);
    }

    if (index.size() != locations.size()) {
        state.SkipWithError("Unexpected number of indexed locations");
    }
    state.counters["bytes"] = GetBytes(index);
    state.SetItemsProcessed(state.iterations() * locations.size());
}

void Move(benchmark::State& state) {
    const auto locations = Locations(state.range(0), state.range(1));
    Index index;
    Populate(index, locations);
    double direction = -1;

    for (auto _ : state) {
        for (const auto& [name, point] : locations) {
            index.add(name, Index::Longitude{direction * point.longitude.value()}, point.latitude);
        }
        direction = -direction;
        benchmark::DoNotOptimize(index);
    }

    if (index.size() != locations.size() || !std::ranges::all_of(locations, [&](const auto& location) {
        const auto point = index.position(location.name);
        return point && point->longitude.value() == -direction * location.point.longitude.value()
            && point->latitude == location.point.latitude;
    })) {
        state.SkipWithError("Incorrect positions after moving points");
    }
    state.SetItemsProcessed(state.iterations() * locations.size());
}

void MoveCoincident(benchmark::State& state) {
    const size_t count = state.range(0);
    auto locations = Locations(count, true);
    for (auto& location : locations) location.point = kCenter;

    Index index;
    Populate(index, locations);
    double longitude = kCenter.longitude.value();

    for (auto _ : state) {
        longitude = -longitude;
        for (const auto& location : locations) {
            index.add(location.name, Index::Longitude{longitude}, kCenter.latitude);
        }
        benchmark::DoNotOptimize(index);
    }

    if (index.size() != count || !std::ranges::all_of(locations, [&](const auto& location) {
        const auto point = index.position(location.name);
        return point && point->longitude.value() == longitude && point->latitude == kCenter.latitude;
    })) {
        state.SkipWithError("Incorrect positions after moving coincident points");
    }
    state.SetItemsProcessed(state.iterations() * count);
}

void Search(benchmark::State& state, bool ascending) {
    const auto locations = Locations(state.range(0), state.range(1));
    const double radius = state.range(2);
    const size_t limit = state.range(3);
    Index index;
    Populate(index, locations);

    std::vector<std::pair<double, size_t>> reference;
    for (size_t position = 0; position < locations.size(); ++position) {
        const double distance = index.distance("0", locations[position].name).value();
        if (distance <= radius) {
            reference.emplace_back(distance, position);
        }
    }

    std::ranges::sort(reference, {}, [ascending](const auto& entry) {
        return std::pair{ascending ? entry.first : -entry.first, entry.second};
    });
    if (limit && limit < reference.size()) {
        reference.resize(limit);
    }

    auto search = [&] {
        return index.search(kCenter.longitude, kCenter.latitude, radius, ascending, limit);
    };
    Index::SearchStats stats;
    const auto initial = index.search(kCenter.longitude, kCenter.latitude, radius, ascending, limit, &stats);
    if (!std::ranges::equal(initial, reference, [&](const auto& actual, const auto& expected) {
        return actual.name == locations[expected.second].name && actual.distance_meters == expected.first;
    })) {
        state.SkipWithError("Search differs from exhaustive scan");
        return;
    }

    state.counters["candidates"] = stats.candidates;
    state.counters["results"] = initial.size();
    state.counters["bytes"] = GetBytes(index);
    for (auto _ : state) {
        auto results = search();
        benchmark::DoNotOptimize(results);
    }
}

constexpr auto kSearchCases = [](auto* benchmark) {
    benchmark->Args({1024, 1, 500, 5})->Args({16384, 1, 500, 5})
        ->Args({16384, 1, 5000, 20})->Args({16384, 1, 20000, 5})
        ->Args({16384, 1, 20000, 0})->Args({16384, 0, 5000, 5})
        ->Args({16384, 0, 20000000, 20});
    for (int size : {1024, 4096}) {
        benchmark->Args({size, 1, 20000, 5})->Args({size, 1, 20000, 0});
    }
};

BENCHMARK(Insert)->ArgsProduct({{1024, 16384}, {0, 1}});
BENCHMARK(Move)->ArgsProduct({{1024, 4096, 16384}, {0, 1}});
BENCHMARK(MoveCoincident)->Arg(1024)->Arg(4096)->Arg(16384);
BENCHMARK_CAPTURE(Search, Ascending, true)->Apply(kSearchCases);
BENCHMARK_CAPTURE(Search, Descending, false)->Apply(kSearchCases);

} // namespace
