#include <string>

#include "database_test.hpp"

namespace valstore::tests {

TEST_F(DatabaseTest, PopValidatesCountBeforeRemoval) {
    run("RPUSH l a b");
    for (auto cmd : {"LPOP l -1", "RPOP l x", "LPOP l 1 2"}) {
        EXPECT_TRUE(run(cmd).starts_with("(error)"));
    }
    EXPECT_EQ(run("LINDEX l -3"), "(nil)");
    EXPECT_EQ(run("RPOP l 0"), "(empty array)");
    EXPECT_EQ(run("LPOP l"), "\"a\"");
    EXPECT_EQ(run("RPOP l 2"), "1) \"b\"");
    EXPECT_EQ(run("EXISTS l"), "(integer) 0");
    EXPECT_EQ(run("LPOP l 1"), "(empty array)");
    EXPECT_EQ(run("RPOP l"), "(nil)");
}

TEST_F(DatabaseTest, ListRepliesRetainValuesAfterMutationAndDeletion) {
    const std::string value(80, 'x');
    run("RPUSH items first " + value + " last");
    auto range = database.execute("LRANGE items -2 -1");
    auto item = database.execute("LINDEX items -2");
    auto popped = database.execute("RPOP items 2");
    run("DEL items");

    EXPECT_EQ(valstore::formatter::Format(range), "1) \"" + value + "\"\n2) \"last\"");
    EXPECT_EQ(valstore::formatter::Format(item), "\"" + value + "\"");
    EXPECT_EQ(valstore::formatter::Format(popped), "1) \"last\"\n2) \"" + value + "\"");
}

TEST_F(DatabaseTest, ListEditsCheckArgumentsAndPivotBeforeMemoryLimit) {
    run("RPUSH items a b a");
    database.set_maxmemory(database.memory_usage());

    EXPECT_EQ(run("LINSERT missing AFTER a x"), "(integer) 0");
    EXPECT_EQ(run("LINSERT items BEFORE missing x"), "(integer) -1");
    EXPECT_EQ(run("LSET items 5 longer"), "(error) Error: index out of range");
    EXPECT_TRUE(run("LINSERT items BEFORE a x").starts_with("(error) OOM"));
    EXPECT_EQ(run("LRANGE items 0 -1"), "1) \"a\"\n2) \"b\"\n3) \"a\"");
}

} // namespace valstore::tests
