#include <gtest/gtest.h>

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "database/storage/values/list_type.hpp"

namespace {

using valstore::storage::types::ListType;

TEST(ListType, ConstructedAndAppendedListsAccountForTheSameBytes) {
    ListType constructed{std::deque<std::string>{"a", "longer", ""}};
    ListType appended;
    for (auto value : {"a", "longer", ""}) appended.r_push(value);

    EXPECT_EQ(constructed.range(0, -1), appended.range(0, -1));
    EXPECT_EQ(GetBytes(constructed), GetBytes(appended));
}

TEST(ListType, PushAndPopPreserveBothEnds) {
    ListType list;
    list.r_push("middle");
    list.l_push("first");
    list.r_push("last");
    EXPECT_EQ(list.size(), 3u);
    EXPECT_EQ(list.l_pop(), "first");
    EXPECT_EQ(list.r_pop(), "last");
    EXPECT_EQ(list.l_pop(), "middle");

    EXPECT_TRUE(list.empty());
    EXPECT_FALSE(list.l_pop());
    EXPECT_FALSE(list.r_pop());
}

TEST(ListType, BatchPopFollowsDirectionAndStopsAtEmpty) {
    ListType list;
    for (auto value : {"a", "b", "c", "d"}) list.r_push(value);

    EXPECT_EQ(list.r_pop(2), (std::vector<std::string>{"d", "c"}));
    EXPECT_EQ(list.l_pop(10), (std::vector<std::string>{"a", "b"}));
    EXPECT_TRUE(list.empty());
}

TEST(ListType, ReadAndWriteRespectNegativeIndexBounds) {
    ListType list;
    list.r_push("first");
    list.r_push("last");

    EXPECT_TRUE(list.set(-1, "replacement"));
    EXPECT_FALSE(list.set(2, "extra"));
    EXPECT_EQ(list.index(-1), "replacement");
    EXPECT_EQ(list.index(-2), "first");
    EXPECT_FALSE(list.index(-3));
    EXPECT_FALSE(list.index(2));
}

TEST(ListType, InsertionRequiresAnExistingPivot) {
    ListType list;
    list.r_push("pivot");
    EXPECT_EQ(list.insert(true, "pivot", "before"), 2u);
    EXPECT_EQ(list.insert(false, "pivot", "after"), 3u);
    EXPECT_FALSE(list.insert(true, "absent", "extra"));
    EXPECT_EQ(list.range(0, -1), (std::vector<std::string>{"before", "pivot", "after"}));
}

struct RangeCase {
    const char* name;
    int64_t start;
    int64_t stop;
    std::vector<std::string> expected;
};

class ListRange : public testing::TestWithParam<RangeCase> {};

TEST_P(ListRange, MatchesExpected) {
    ListType list;
    for (const auto* value : {"a", "b", "c", "d"}) list.r_push(value);

    const auto& range = GetParam();
    EXPECT_EQ(list.range(range.start, range.stop), range.expected);
}

INSTANTIATE_TEST_SUITE_P(Bounds, ListRange, testing::Values(
    RangeCase{"NegativeStart", -2, -1, {"c", "d"}},
    RangeCase{"Reversed", 2, 1, {}},
    RangeCase{"Clamped", 0, 100, {"a", "b", "c", "d"}},
    RangeCase{"PastEnd", 4, 8, {}},
    RangeCase{"BeforeStart", -8, -6, {}}
), [](const auto& test) { return test.param.name; });

} // namespace
