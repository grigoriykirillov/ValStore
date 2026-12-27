#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <type_traits>

#include "database/storage/values/geo/coordinates/coordinates.hpp"

namespace valstore::storage::types::geo {
namespace {

template <typename Coordinate>
class CoordinateTest : public testing::Test {};

struct CoordinateName {
    template <typename Coordinate>
    static std::string GetName(int) {
        if constexpr (std::is_same_v<Coordinate, Latitude>) return "Latitude";
        return "Longitude";
    }
};

using Coordinates = testing::Types<Latitude, Longitude>;
TYPED_TEST_SUITE(CoordinateTest, Coordinates, CoordinateName);

TYPED_TEST(CoordinateTest, AcceptsOnlyFiniteValuesWithinInclusiveBounds) {
    EXPECT_TRUE(TypeParam{}.is_valid());
    EXPECT_TRUE(TypeParam{0}.is_valid());
    EXPECT_TRUE(TypeParam{TypeParam::kMin}.is_valid());
    EXPECT_TRUE(TypeParam{TypeParam::kMax}.is_valid());

    EXPECT_FALSE(TypeParam{TypeParam::kMin - 0.001}.is_valid());
    EXPECT_FALSE(TypeParam{TypeParam::kMax + 0.001}.is_valid());
    EXPECT_FALSE(TypeParam{std::numeric_limits<double>::quiet_NaN()}.is_valid());
    EXPECT_FALSE(TypeParam{std::numeric_limits<double>::infinity()}.is_valid());
}

TYPED_TEST(CoordinateTest, ArithmeticPreservesUnits) {
    const TypeParam first{10};
    const TypeParam second{5};

    EXPECT_EQ(first + second, TypeParam{15});
    EXPECT_EQ(first - second, second);
    EXPECT_EQ(first * 2, TypeParam{20});
    EXPECT_EQ(2 * first, TypeParam{20});
    EXPECT_EQ(first / 2, second);
    EXPECT_EQ(-first, TypeParam{-10});
}

TYPED_TEST(CoordinateTest, CompoundAssignmentUpdatesValue) {
    TypeParam coordinate{10};
    coordinate += TypeParam{5};
    EXPECT_EQ(coordinate, TypeParam{15});
    coordinate -= TypeParam{3};
    EXPECT_EQ(coordinate, TypeParam{12});
    coordinate *= 2;
    EXPECT_EQ(coordinate, TypeParam{24});
    coordinate /= 4;
    EXPECT_EQ(coordinate, TypeParam{6});
}

TYPED_TEST(CoordinateTest, OrdersSignedValues) {
    EXPECT_LT(TypeParam{-10}, TypeParam{0});
    EXPECT_EQ(TypeParam{5}, TypeParam{5});
    EXPECT_GT(TypeParam{10}, TypeParam{5});
}

TEST(GeographicCoordinates, LiteralsAndExplicitConversionsPreserveDegrees) {
    EXPECT_DOUBLE_EQ((55.75_lat).value(), 55.75);
    EXPECT_DOUBLE_EQ((37.61_lon).value(), 37.61);
    EXPECT_EQ(static_cast<Longitude>(45.0_lat), 45.0_lon);
    EXPECT_EQ(static_cast<Latitude>(60.0_lon), 60.0_lat);
}

} // namespace
} // namespace valstore::storage::types::geo
