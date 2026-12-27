#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include "database/storage/values/geo/index/geo_index.hpp"

namespace {

using valstore::storage::types::GeoSpatialIndex;
using Lon = GeoSpatialIndex::Longitude;
using Lat = GeoSpatialIndex::Latitude;
using GeoEntry = GeoSpatialIndex::GeoEntry;
using valstore::storage::types::geo::operator""_lat;
using valstore::storage::types::geo::operator""_lon;

static constexpr GeoEntry kParis {"Paris", 2.3522_lon, 48.8566_lat};
static constexpr GeoEntry kLondon {"London", -0.1276_lon, 51.5074_lat};
static constexpr GeoEntry kBerlin {"Berlin", 13.4050_lon, 52.5200_lat};

TEST(GeoSpatialIndex, ReplacingCoordinatesDoesNotAddAnotherPoint) {
    GeoSpatialIndex index;
    const auto empty_copy = index;
    EXPECT_TRUE(empty_copy.empty());
    EXPECT_EQ(GetBytes(empty_copy), sizeof(GeoSpatialIndex));
    EXPECT_FALSE(index.position("Paris"));
    ASSERT_EQ(index.add(kParis), 1u);
    EXPECT_EQ(index.add(kParis, kLondon, kBerlin), 2u);

    EXPECT_EQ(index.add("Paris", 0.0_lon, 0.0_lat), 0u);
    ASSERT_EQ(index.size(), 3u);
    const auto position = index.position("Paris");
    ASSERT_TRUE(position);
    EXPECT_EQ(position->longitude, 0.0_lon);
    EXPECT_EQ(position->latitude, 0.0_lat);
}

TEST(GeoSpatialIndex, DistanceRequiresBothPointsAndIsSymmetric) {
    GeoSpatialIndex index;
    EXPECT_FALSE(index.distance("Paris", "London"));
    index.add(kParis);
    EXPECT_FALSE(index.distance("Paris", "London"));
    EXPECT_TRUE(index.search(kLondon.longitude, kLondon.latitude, 1000, true).empty());

    index.add(kLondon, kBerlin);
    const auto distance = index.distance("Paris", "London");
    ASSERT_TRUE(distance);
    EXPECT_NEAR(*distance, 343000.0, 5000.0);
    EXPECT_EQ(distance, index.distance("London", "Paris"));
    EXPECT_NEAR(index.distance("London", "Berlin").value(), 936000.0, 5000.0);
}

TEST(GeoSpatialIndex, SearchCrossesDateLineAndIncludesPole) {
    GeoSpatialIndex index;
    for (int i = 0; i < 500; ++i) {
        index.add(std::to_string(i), Lon{double(i % 360 - 180)}, Lat{0});
    }
    index.add("across", Lon{-179.99}, Lat{60});
    index.add("near", Lon{179.99}, Lat{60});
    index.add("polar", Lon{-90}, Lat{85});

    auto hits = index.search(Lon{179.99}, Lat{60}, 2000, true);
    ASSERT_EQ(hits.size(), 2u);
    EXPECT_EQ(hits[0].name, "near");
    EXPECT_EQ(hits[1].name, "across");

    auto polar = index.search(Lon{90}, Lat{85}, 1200000, true);
    ASSERT_EQ(polar.size(), 1u);
    EXPECT_EQ(polar[0].name, "polar");
}

TEST(GeoSpatialIndex, CoincidentPointsAndMovingBetweenQuadrants) {
    GeoSpatialIndex index;
    for (int i = 0; i < 500; ++i) {
        index.add(std::to_string(i), Lon{0}, Lat{0});
    }
    auto copy = index;
    for (int i = 0; i < 250; ++i) {
        EXPECT_EQ(index.add(std::to_string(i), Lon{-120}, Lat{-45}), 0u);
    }
    EXPECT_EQ(index.search(Lon{0}, Lat{0}, 0, true).size(), 250u);
    EXPECT_EQ(index.search(Lon{-120}, Lat{-45}, 0, true).size(), 250u);
    EXPECT_EQ(copy.search(Lon{0}, Lat{0}, 0, true).size(), 500u);
    auto first = index.search(Lon{-120}, Lat{-45}, 0, true, 2);
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0].name, "0");
    EXPECT_EQ(first[1].name, "1");
}

TEST(GeoSpatialIndex, SearchMatchesExhaustiveDistancesAfterUpdates) {
    std::mt19937 rng{2026};
    std::uniform_real_distribution<double> longitude{-180, 180};
    std::uniform_real_distribution<double> latitude{-85, 85};
    GeoSpatialIndex index;
    for (int i = 0; i < 3000; ++i) {
        index.add(std::to_string(i % 2000), Lon{longitude(rng)}, Lat{latitude(rng)});
    }

    auto names = index.keys();
    for (int i = 0; i < 60; ++i) {
        const auto& origin = names[i];
        auto point = index.position(origin).value();
        const double radius = *index.distance(origin, names[i + 1]);
        const bool ascending = i % 2 == 0;
        const size_t limit = i % 3 == 0 ? 5 : 0;

        std::vector<std::pair<double, std::string>> expected;
        for (const auto& name : names) {
            double distance = *index.distance(origin, name);
            if (distance <= radius) {
                expected.emplace_back(distance, name);
            }
        }
        std::ranges::sort(expected);
        if (!ascending) std::ranges::reverse(expected);
        if (limit && expected.size() > limit) expected.resize(limit);

        auto actual = index.search(point.longitude, point.latitude, radius, ascending, limit);
        ASSERT_EQ(actual.size(), expected.size());
        for (size_t j = 0; j < actual.size(); ++j) {
            ASSERT_EQ(actual[j].name, expected[j].second);
        }
    }
}

TEST(GeoSpatialIndex, LimitedSearchPreservesInsertionOrderForEqualDistances) {
    GeoSpatialIndex index;
    for (int position = 0; position < 160; ++position) {
        const double longitude = position % 2 == 0 ? 1 : -1;
        index.add(std::to_string(position), Lon{longitude}, Lat{0});
    }
    index.add("center", Lon{0}, Lat{0});

    const double radius = index.distance("center", "0").value();
    for (bool ascending : {false, true}) {
        const auto all = index.search(Lon{0}, Lat{0}, radius, ascending);
        ASSERT_EQ(all.size(), 161u);
        for (size_t position = 0; position < 160; ++position) {
            EXPECT_EQ(all[position + ascending].name, std::to_string(position));
        }

        for (size_t limit : {1u, 5u, 160u, 161u, 1000000u}) {
            const auto limited = index.search(Lon{0}, Lat{0}, radius, ascending, limit);
            ASSERT_EQ(limited.size(), std::min(limit, all.size()));
            for (size_t position = 0; position < limited.size(); ++position) {
                EXPECT_EQ(limited[position].name, all[position].name);
                EXPECT_EQ(limited[position].distance_meters, all[position].distance_meters);
            }
        }
    }
}

TEST(GeoSpatialIndex, LimitedSearchAcrossDateLineAfterMovingPoints) {
    GeoSpatialIndex index;
    index.add("origin", Lon{179.99}, Lat{84.99});
    for (int position = 0; position < 256; ++position) {
        index.add(std::to_string(position), Lon{-10}, Lat{-35});
    }
    for (int position = 0; position < 128; ++position) {
        index.add(std::to_string(position), Lon{-179.99 + position * 0.001}, Lat{84.99});
    }

    const auto radius = index.distance("origin", "64").value();
    const auto nearest = index.search(Lon{179.99}, Lat{84.99}, radius, true, 2);
    ASSERT_EQ(nearest.size(), 2u);
    EXPECT_EQ(nearest[0].name, "origin");
    EXPECT_EQ(nearest[1].name, "0");

    const auto farthest = index.search(Lon{179.99}, Lat{84.99}, radius, false, 1);
    ASSERT_EQ(farthest.size(), 1u);
    EXPECT_EQ(farthest.front().name, "64");
}

TEST(GeoSpatialIndex, DateLineEndpointsRepresentTheSameLocation) {
    GeoSpatialIndex index;
    index.add("west", Lon{-180}, Lat{20});
    index.add("east", Lon{180}, Lat{20});

    EXPECT_EQ(index.distance("west", "east"), 0.0);
    const auto results = index.search(Lon{180}, Lat{20}, 0, true);
    ASSERT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0].name, "west");
    EXPECT_EQ(results[1].name, "east");
}

TEST(GeoSpatialIndex, DenseSearchMatchesFullScanOnBothSidesOfDateLine) {
    std::mt19937 random{142};
    std::uniform_real_distribution<double> offset{-0.05, 0.05};
    GeoSpatialIndex index;
    for (int position = 0; position < 1500; ++position) {
        const double longitude = 180 + offset(random);
        index.add(std::to_string(position), Lon{longitude > 180 ? longitude - 360 : longitude}, Lat{80 + offset(random)});
    }

    const auto names = index.keys();
    for (int query = 0; query < 30; ++query) {
        const auto& origin = names[query];
        const auto center = index.position(origin).value();
        const double radius = index.distance(origin, names[query + 1]).value();
        std::vector<std::pair<double, std::string>> expected;
        for (const auto& member : names) {
            const double distance = index.distance(origin, member).value();
            if (distance <= radius) {
                expected.emplace_back(distance, member);
            }
        }

        std::ranges::sort(expected);
        for (bool ascending : {true, false}) {
            if (!ascending) std::ranges::reverse(expected);

            const auto results = index.search(center.longitude, center.latitude, radius, ascending, 7);
            ASSERT_EQ(results.size(), std::min(size_t{7}, expected.size()));
            for (size_t position = 0; position < results.size(); ++position) {
                EXPECT_EQ(results[position].name, expected[position].second);
                EXPECT_EQ(results[position].distance_meters, expected[position].first);
            }
        }
    }
}

TEST(GeoSpatialIndex, RepeatedMovesPreserveMembershipAfterLeafSplitsAndCopies) {
    constexpr size_t kCount = 257;
    GeoSpatialIndex original;
    for (size_t index = 0; index < kCount; ++index) {
        original.add(std::to_string(index), Lon{0}, Lat{0});
    }

    GeoSpatialIndex copy;
    copy.add(kParis);
    copy = original;
    ASSERT_FALSE(copy.position("Paris"));
    for (double longitude : {120.0, -120.0, 60.0, -60.0, 20.0, -20.0, 0.0}) {
        for (size_t index = 0; index < kCount; ++index) {
            const auto name = std::to_string(index * 31 % kCount);
            ASSERT_EQ(copy.add(name, Lon{longitude}, Lat{0}), 0u);
        }

        const auto matches = copy.search(Lon{longitude}, Lat{0}, 0, true);
        ASSERT_EQ(matches.size(), kCount);
        for (size_t index = 0; index < kCount; ++index) {
            EXPECT_EQ(matches[index].name, std::to_string(index));
        }
    }

    EXPECT_EQ(original.search(Lon{0}, Lat{0}, 0, true).size(), kCount);
}

} // namespace
