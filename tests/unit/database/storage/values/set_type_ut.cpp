#include <gtest/gtest.h>

#include <gmock/gmock.h>

#include <string>
#include <string_view>

#include "database/storage/values/set_type.hpp"

namespace {

using valstore::storage::types::SetType;

using testing::UnorderedElementsAre;

TEST(SetType, AddingAndRemovingDuplicatesTracksMembership) {
    SetType members;
    EXPECT_TRUE(members.empty());
    EXPECT_EQ(members.size(), 0u);

    EXPECT_TRUE(members.add("first"));
    EXPECT_FALSE(members.add("first"));
    EXPECT_EQ(members.size(), 1u);
    EXPECT_TRUE(members.is_member("first"));
    EXPECT_FALSE(members.is_member("second"));

    EXPECT_TRUE(members.remove("first"));
    EXPECT_FALSE(members.remove("first"));
    EXPECT_TRUE(members.empty());
}

class SetAlgebraTest : public testing::Test {
protected:
    SetType first;
    SetType second;

    void SetUp() override {
        first.add("left");
        first.add("shared");
        second.add("shared");
        second.add("right");
    }
};

TEST_F(SetAlgebraTest, UnionIncludesSharedMemberOnce) {
    EXPECT_THAT(SetType::Unite(first, second).members(), UnorderedElementsAre("left", "shared", "right"));
    EXPECT_THAT(SetType::Unite(first, SetType{}).members(), UnorderedElementsAre("left", "shared"));
    EXPECT_TRUE(SetType::Unite().empty());
}

TEST_F(SetAlgebraTest, IntersectionHandlesAliasingAndDisjointSets) {
    EXPECT_THAT(SetType::Inter(first, second).members(), UnorderedElementsAre("shared"));
    EXPECT_THAT(SetType::Inter(first, first).members(), UnorderedElementsAre("left", "shared"));

    ASSERT_TRUE(second.remove("shared"));
    EXPECT_TRUE(SetType::Inter(first, second).empty());
}

TEST_F(SetAlgebraTest, DifferencePreservesOnlyUnsharedMembersOfFirstOperand) {
    EXPECT_THAT(SetType::Diff(first, second).members(), UnorderedElementsAre("left"));
    EXPECT_THAT(SetType::Diff(first).members(), UnorderedElementsAre("left", "shared"));
    EXPECT_TRUE(SetType::Diff(first, first).empty());
}

TEST_F(SetAlgebraTest, MoveChangesBothOperandsOnlyWhenMemberExists) {
    EXPECT_FALSE(SetType::Move(first, second, "absent"));
    EXPECT_TRUE(SetType::Move(first, second, "left"));

    EXPECT_THAT(first.members(), UnorderedElementsAre("shared"));
    EXPECT_THAT(second.members(), UnorderedElementsAre("left", "right", "shared"));
}

TEST(SetType, MoveUsesMemberBeforeErasingItsStorage) {
    SetType source;
    SetType destination;
    const std::string name(128, 'x');
    source.add(name);
    const std::string_view member = *source.member_names().begin();

    ASSERT_TRUE(SetType::Move(source, source, member));
    ASSERT_TRUE(SetType::Move(source, destination, member));

    EXPECT_TRUE(source.empty());
    EXPECT_EQ(source.member_bytes(), 0u);
    EXPECT_TRUE(destination.is_member(name));
    EXPECT_EQ(destination.member_bytes(), name.size());
}

} // namespace
