#include <string>
#include <utility>

#include "database_test.hpp"

namespace valstore::tests {

TEST_F(DatabaseTest, SearchCanOverwriteSource) {
    run("GEOADD map 0 0 p 10 10 q");
    EXPECT_EQ(run("GEOSEARCHSTORE map map FROMLONLAT 0 0 BYRADIUS 10 km"), "(integer) 1");
    EXPECT_EQ(run("GEOKEYS map"), "1) \"p\"");
    EXPECT_EQ(run("GEOSEARCHSTORE map map FROMLONLAT 10 10 BYRADIUS 1 km"), "(integer) 0");
    EXPECT_EQ(run("EXISTS map"), "(integer) 0");
}

TEST_F(DatabaseTest, InvalidGeoArgumentsDoNotChangeIndex) {
    EXPECT_TRUE(run("GEOADD g 0 0 p 1 90 q").starts_with("(error)"));
    EXPECT_EQ(run("EXISTS g"), "(integer) 0");
    EXPECT_TRUE(run("GEOPOS g").starts_with("(error)"));
    EXPECT_TRUE(run("GEOSEARCH g FROMLONLAT 0 0 BYRADIUS -1 km").starts_with("(error)"));
}

TEST_F(DatabaseTest, FailedGeoBatchPreservesExistingPoints) {
    run("GEOADD g 0 0 p");
    const auto used = database.memory_usage();
    database.set_maxmemory(used);
    EXPECT_TRUE(run("GEOADD g 1 2 p 3 4 q").starts_with("(error) OOM"));
    EXPECT_EQ(run("GEOPOS g p q"), "1) \"0.000000 0.000000\"\n2) (nil)");
    EXPECT_EQ(database.memory_usage(), used);
}

struct InvalidSearch {
    const char* name;
    const char* arguments;
    const char* reason;
};

class InvalidSearchTest : public DatabaseTest, public testing::WithParamInterface<InvalidSearch> {};

TEST_P(InvalidSearchTest, RejectsInvalidQueryAndKeepsDestination) {
    ASSERT_EQ(run("SET destination original"), "OK");
    ASSERT_EQ(run("EXPIRE destination 3600"), "(true)");
    ASSERT_EQ(run("GEOADD source 1 2 home"), "(integer) 1");
    const auto memory = database.memory_usage();

    const auto& query = GetParam();
    const auto expected = std::string{"(error) Error: "} + query.reason;
    EXPECT_EQ(run(std::string{"GEOSEARCH source "} + query.arguments), expected);
    EXPECT_EQ(run(std::string{"GEOSEARCHSTORE destination source "} + query.arguments), expected);

    EXPECT_EQ(run("GET destination"), "\"original\"");
    EXPECT_TRUE(run("TTL destination").starts_with("(integer)"));
    EXPECT_EQ(database.memory_usage(), memory);
}

constexpr auto kMissingArguments = "wrong number of arguments";

INSTANTIATE_TEST_SUITE_P(Validation, InvalidSearchTest, testing::Values(
    InvalidSearch{"MissingOrigin", "", kMissingArguments},
    InvalidSearch{"UnknownOrigin", "FROMMEMBER home", "syntax error: only FROMLONLAT is supported"},
    InvalidSearch{"MissingLatitude", "FROMLONLAT 0", kMissingArguments},
    InvalidSearch{"Longitude", "FROMLONLAT 181 0", "invalid longitude or latitude"},
    InvalidSearch{"Latitude", "FROMLONLAT 0 90", "invalid longitude or latitude"},
    InvalidSearch{"MissingShape", "FROMLONLAT 0 0", kMissingArguments},
    InvalidSearch{"UnknownShape", "FROMLONLAT 0 0 BYBOX", "syntax error: only BYRADIUS is supported"},
    InvalidSearch{"MissingUnit", "FROMLONLAT 0 0 BYRADIUS 10", kMissingArguments},
    InvalidSearch{"Unit", "FROMLONLAT 0 0 BYRADIUS 10 cm", "unsupported unit"},
    InvalidSearch{"Negative", "FROMLONLAT 0 0 BYRADIUS -1 km", "radius must be non-negative"},
    InvalidSearch{"Count", "FROMLONLAT 1 2 BYRADIUS 10 km COUNT 0", "COUNT must be a positive integer"},
    InvalidSearch{"Option", "FROMLONLAT 1 2 BYRADIUS 10 km invalid", "syntax error"}
), [](const auto& test) { return test.param.name; });

TEST_F(DatabaseTest, DistanceAndRadiusAgreeAcrossUnits) {
    ASSERT_EQ(run("GEOADD map 0 0 home 0.01 0 park"), "(integer) 2");
    EXPECT_EQ(run("GEOCOORDS map park"), "(0.01, 0)");
    EXPECT_EQ(run("GEODIST map home missing"), "(nil)");

    const auto distance = database.execute("GEODIST map home park");
    const auto* meters = distance.get_if<Reply::Double>();
    ASSERT_NE(meters, nullptr);
    ASSERT_NEAR(meters->value, 1112, 2);

    for (const auto& [unit, factor] : {std::pair{"m", 1.0}, {"km", 0.001}, {"mi", 1.0 / 1609.344}, {"ft", 3.28084}}) {
        SCOPED_TRACE(unit);
        const auto converted = database.execute(std::string{"GEODIST map home park "} + unit);
        const auto* result = converted.get_if<Reply::Double>();
        ASSERT_NE(result, nullptr);
        EXPECT_NEAR(result->value, meters->value * factor, 1e-8);

        const std::string search = "GEOSEARCH map FROMLONLAT 0 0 BYRADIUS ";
        EXPECT_EQ(run(search + std::to_string(1200 * factor) + " " + unit + " DESC COUNT 1"), "1) \"park\"");
        EXPECT_EQ(run(search + std::to_string(1000 * factor) + " " + unit + " ASC"), "1) \"home\"");
    }
}

TEST_F(DatabaseTest, SearchStoreHandlesMissingSourceAndInsufficientMemory) {
    ASSERT_EQ(run("GEOADD source 0 0 home"), "(integer) 1");
    ASSERT_EQ(run("SET destination old"), "OK");
    database.set_maxmemory(database.memory_usage());

    EXPECT_TRUE(run("GEOSEARCHSTORE destination source FROMLONLAT 0 0 BYRADIUS 1 km").starts_with("(error) OOM"));
    EXPECT_EQ(run("GET destination"), "\"old\"");
    EXPECT_EQ(run("GEOSEARCHSTORE destination missing FROMLONLAT 0 0 BYRADIUS 1 km"), "(integer) 0");
    EXPECT_EQ(run("EXISTS destination"), "(integer) 0");
}

} // namespace valstore::tests
