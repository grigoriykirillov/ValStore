#include <set>
#include <vector>

#include "database_test.hpp"

namespace valstore::tests {

TEST_F(DatabaseTest, MoveChecksDestinationBeforeRemoval) {
    run("SADD src a");
    run("SET dst text");
    EXPECT_EQ(run("SMOVE src dst absent"), "(false)");
    EXPECT_TRUE(run("SMOVE src dst a").starts_with("(error) WRONGTYPE"));
    EXPECT_EQ(run("SMOVE src src a"), "(true)");
    EXPECT_EQ(run("SISMEMBER src a"), "(true)");
    EXPECT_EQ(run("GET dst"), "\"text\"");
}

TEST_F(DatabaseTest, MoveToNewKeyDuringRehash) {
    for (int i = 0; i < 12; ++i) {
        run("SADD s" + std::to_string(i) + " v");
    }
    EXPECT_EQ(run("SMOVE s0 d v"), "(true)");
    EXPECT_EQ(run("EXISTS s0"), "(integer) 0");
    EXPECT_EQ(run("SISMEMBER d v"), "(true)");
    EXPECT_EQ(run("DBSIZE"), "(integer) 12");
}

TEST_F(DatabaseTest, SetRepliesOwnStringsAfterKeysAreRemoved) {
    const std::string member(128, 'x');
    run("SADD first " + member);
    run("SADD second " + member);
    auto intersection = database.execute("SINTER first second second");
    auto difference = database.execute("SDIFF first missing");
    auto members = database.execute("SMEMBERS first");
    auto combined = database.execute("SUNION missing first second first");
    run("DEL first second");

    for (const auto* reply : {&intersection, &difference, &members, &combined}) {
        EXPECT_EQ(valstore::formatter::Format(*reply), "1) \"" + member + "\"");
    }
}

TEST_F(DatabaseTest, SetAlgebraValidatesTrailingKeysEvenForEmptyResults) {
    run("SADD first item");
    run("SET wrong value");

    for (auto query : {"SDIFF missing first wrong", "SDIFF first first wrong",
                       "SUNION missing first wrong", "SINTER missing first wrong"}) {
        EXPECT_TRUE(run(query).starts_with("(error) WRONGTYPE")) << query;
    }
}

TEST_F(DatabaseTest, MoveLastMemberToNewKeyAtExactLimit) {
    run("SADD source member");
    const auto before = database.memory_usage();
    database.set_maxmemory(before);
    EXPECT_EQ(run("SMOVE source target member"), "(true)");
    EXPECT_EQ(run("EXISTS source"), "(integer) 0");
    EXPECT_EQ(run("SISMEMBER target member"), "(true)");
    EXPECT_EQ(database.memory_usage(), before);
}

TEST_F(DatabaseTest, SetAlgebraMatchesReferenceWithRepeatedAndMissingKeys) {
    std::set<std::string> first;
    std::set<std::string> second;
    std::set<std::string> third;
    for (size_t index = 0; index < 180; ++index) {
        const auto member = std::string(index % 2 ? 80 : 1, 'x') + std::to_string(index);
        if (index % 2 == 0) first.insert(member);
        if (index % 3 == 0) second.insert(member);
        if (index % 5 == 0) third.insert(member);
    }

    auto load = [&](std::string key, const auto& members) {
        for (const auto& member : members) run("SADD " + key + " " + member);
    };
    load("first", first);
    load("second", second);
    load("third", third);

    auto combined = first;
    combined.insert(second.begin(), second.end());
    combined.insert(third.begin(), third.end());
    auto difference = first;
    auto intersection = first;
    std::erase_if(difference, [&](const auto& item) { return second.contains(item) || third.contains(item); });
    std::erase_if(intersection, [&](const auto& item) { return !second.contains(item) || !third.contains(item); });

    auto check = [&](std::string_view command, const auto& expected) {
        auto reply = database.execute(command);
        auto* array = reply.get_if<valstore::Reply::Array>();
        ASSERT_NE(array, nullptr);
        EXPECT_EQ(array->elements.size(), expected.size());

        std::set<std::string> actual;
        for (const auto& item : array->elements) {
            ASSERT_TRUE(item.has_value());
            actual.insert(*item);
        }
        EXPECT_EQ(actual, expected);
    };

    check("SUNION first second missing third second", combined);
    check("SDIFF first missing second third second", difference);
    check("SINTER first second third second", intersection);
    check("SDIFF first first", std::set<std::string>{});
    check("SINTER first missing", std::set<std::string>{});
    check("SMEMBERS first", first);
    check("SMEMBERS second", second);
}

class SetRemovalTest : public DatabaseTest, public testing::WithParamInterface<int> {};

TEST_P(SetRemovalTest, RemovesExistingMembersAfterBatchGrowth) {
    std::string command = "SADD key";
    for (int index = 0; index < GetParam(); ++index) {
        command += " m" + std::to_string(index);
    }
    ASSERT_EQ(run(command), "(integer) " + std::to_string(GetParam()));

    constexpr int removed = 32;
    for (int index = 0; index < removed; ++index) {
        SCOPED_TRACE(index);
        const auto member = "m" + std::to_string(index);
        EXPECT_EQ(run("SREM key " + member), "(integer) 1");
        EXPECT_EQ(run("SISMEMBER key " + member), "(false)");
    }

    EXPECT_EQ(run("SCARD key"), "(integer) " + std::to_string(GetParam() - removed));
    EXPECT_EQ(run("SISMEMBER key m32"), "(true)");
    EXPECT_EQ(run("SREM key m0"), "(integer) 0");
}

INSTANTIATE_TEST_SUITE_P(Regression, SetRemovalTest, testing::Values(128, 4096),
    [](const auto& test) { return "Members" + std::to_string(test.param); });

} // namespace valstore::tests
