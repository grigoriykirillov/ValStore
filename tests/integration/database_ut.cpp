#include <thread>
#include <vector>

#include "database_test.hpp"

namespace valstore::tests {

TEST_F(DatabaseTest, OriginalReplyFormat) {
    EXPECT_EQ(run("TTL k"), "(no key)");
    EXPECT_EQ(run("SET k v"), "OK");
    EXPECT_EQ(run("TYPE k"), "\"string\"");
    EXPECT_EQ(run("TTL k"), "(no expiry)");
    EXPECT_EQ(run("EXPIRE k 0"), "(true)");
    EXPECT_EQ(run("GEOADD map 1 2 home"), "(integer) 1");
    ASSERT_EQ(run("RPUSH list item"), "(integer) 1");
    ASSERT_EQ(run("SADD set member"), "(integer) 1");
    EXPECT_EQ(run("TYPE list"), "\"list\"");
    EXPECT_EQ(run("TYPE set"), "\"set\"");
    EXPECT_EQ(run("TYPE map"), "\"geo\"");
    EXPECT_EQ(run("GEOPOS map home missing"), "1) \"1.000000 2.000000\"\n2) (nil)");
    EXPECT_EQ(run("GEODIST map home home"), "0");
}

TEST_F(DatabaseTest, ExpireRemovesKeysImmediately) {
    run("MSET a 1 b 2");
    EXPECT_EQ(run("EXPIRE a 0"), "(true)");
    EXPECT_EQ(run("EXPIRE b -1"), "(true)");
    EXPECT_EQ(run("DBSIZE"), "(integer) 0");
    EXPECT_EQ(run("DEL a b"), "(integer) 0");
    EXPECT_EQ(database.memory_usage().bytes(), 0u);
}

TEST_F(DatabaseTest, UpdatesKeepExpiry) {
    run("SET s a");
    run("RPUSH l a b");
    run("SADD x a b");
    run("SADD y c");
    run("GEOADD g 0 0 p");
    for (auto key : {"s", "l", "x", "y", "g"}) {
        EXPECT_EQ(run(std::string{"EXPIRE "} + key + " 60"), "(true)");
    }
    run("APPEND s b");
    run("LPOP l");
    run("SMOVE x y a");
    run("GEOADD g 1 2 p");
    for (auto key : {"s", "l", "x", "y", "g"}) {
        EXPECT_TRUE(run(std::string{"TTL "} + key).starts_with("(integer)"));
    }
    run("SET s v");
    EXPECT_EQ(run("TTL s"), "(no expiry)");
}

TEST_F(DatabaseTest, OutOfMemoryPreservesValues) {
    run("SET k old");
    run("SADD src a b");
    run("RPUSH l a");
    const auto used = database.memory_usage();
    database.set_maxmemory(used);
    for (auto cmd : {"MSET k new other v", "SMOVE src dst a", "SADD src c", "LINSERT l AFTER a b",
                     "GEOADD g 1 2 p", "SET new value"}) {
        EXPECT_TRUE(run(cmd).starts_with("(error) OOM")) << cmd;
        EXPECT_EQ(database.memory_usage(), used);
    }
    EXPECT_EQ(run("GET k"), "\"old\"");
    EXPECT_EQ(run("SCARD src"), "(integer) 2");
    EXPECT_EQ(run("LLEN l"), "(integer) 1");
    EXPECT_EQ(run("DBSIZE"), "(integer) 3");
}

TEST_F(DatabaseTest, MSetUsesLastValueForRepeatedKeys) {
    EXPECT_EQ(run("MSET x a y b x c"), "OK");
    EXPECT_EQ(run("MGET x y"), "1) \"c\"\n2) \"b\"");
    EXPECT_EQ(run("DBSIZE"), "(integer) 2");
}

TEST_F(DatabaseTest, ConcurrentAppendsPreserveAllWrites) {
    std::vector<std::jthread> workers;
    for (int i = 0; i < 4; ++i) {
        workers.emplace_back([this] {
            for (int j = 0; j < 200; ++j) {
                database.execute("APPEND x a");
                database.execute("STRLEN x");
            }
        });
    }
    workers.clear();
    EXPECT_EQ(run("STRLEN x"), "(integer) 800");
}

TEST_F(DatabaseTest, InPlaceChangesKeepMemoryAccountingConsistent) {
    for (auto line : {"SADD s a a b", "SREM s b", "SMOVE s t a", "SADD s x y",
                      "SMOVE s t x", "RPUSH l a bb ccc", "LPOP l", "RPOP l 1",
                      "LINSERT l BEFORE bb dddd", "LSET l 1 x", "GEOADD g 0 0 home",
                      "GEOADD g 1 2 home 3 4 shop", "APPEND a abc", "APPEND a def"}) {
        ASSERT_FALSE(run(line).starts_with("(error)")) << line;
        size_t bytes = 0;
        for (auto key : {"s", "t", "l", "g", "a"}) {
            bytes += database.memory_usage(key).value_or(valstore::MemoryUnit{}).bytes();
        }
        EXPECT_EQ(database.memory_usage().bytes(), bytes) << line;
    }
    EXPECT_EQ(run("DEL s t l g a"), "(integer) 5");
    EXPECT_EQ(database.memory_usage().bytes(), 0u);
}

TEST_F(DatabaseTest, StoredValuesAndRepliesOutliveInput) {
    {
        std::string input = R"(SET "example\tkey" "a\nb")";
        ASSERT_EQ(run(input), "OK");
    }
    auto reply = database.execute(R"(GET "example\tkey")");
    run(R"(SET "example\tkey" "changed\nvalue")");
    database.clear();
    EXPECT_EQ(database.size(), 0u);
    EXPECT_EQ(valstore::formatter::Format(reply), "\"a\nb\"");
}

TEST_F(DatabaseTest, TtlIndexTracksBatchesAndLastElementRemoval) {
    run("SET s value");
    run("EXPIRE s 90");
    ASSERT_TRUE(database.time_until_next_expiry());
    run("MSET s new another value");
    EXPECT_FALSE(database.time_until_next_expiry());
    run("SADD x v");
    run("EXPIRE x 60");
    run("SMOVE x y v");
    EXPECT_FALSE(database.time_until_next_expiry());
    run("LPUSH l v");
    run("EXPIRE l 60");
    run("LPOP l");
    EXPECT_FALSE(database.time_until_next_expiry());
}

TEST_F(DatabaseTest, StoredArgumentsSurviveLexerReuse) {
    EXPECT_EQ(run(R"(MSET key "a\tb" other 001)"), "OK");
    EXPECT_EQ(run(R"(RPUSH items "c\td" end)"), "(integer) 2");
    EXPECT_EQ(run(R"(SADD members "e\tf" 002)"), "(integer) 2");

    run(R"(SET replacement "overwrite\tthe\tdecoded\tbuffer")");
    EXPECT_EQ(run("GET key"), "\"a\tb\"");
    EXPECT_EQ(run("GET other"), "\"001\"");
    EXPECT_EQ(run("LPOP items"), "\"c\td\"");
    EXPECT_EQ(run(R"(SISMEMBER members "e\tf")"), "(true)");
}

TEST_F(DatabaseTest, MissingLastValueLeavesBatchUnchanged) {
    run("SET key original");
    EXPECT_TRUE(run("MSET key changed other value incomplete").starts_with("(error)"));
    EXPECT_EQ(run("GET key"), "\"original\"");
    EXPECT_EQ(run("EXISTS other incomplete"), "(integer) 0");
}

TEST_F(DatabaseTest, KeysMatchesWildcardsEvenWhenKeyContainsStars) {
    run("SET *abcd value");
    EXPECT_EQ(run("KEYS *?d"), "1) \"*abcd\"");
    EXPECT_EQ(run("KEYS **b?d"), "1) \"*abcd\"");
    EXPECT_EQ(run("KEYS ?*x"), "(empty array)");
    EXPECT_EQ(run("KEYS *cd"), "1) \"*abcd\"");

    auto reply = database.execute("KEYS *?cd");
    run("FLUSHDB");
    EXPECT_EQ(valstore::formatter::Format(reply), "1) \"*abcd\"");
}

TEST_F(DatabaseTest, InvalidConfigDoesNotChangeTheLimit) {
    EXPECT_EQ(run("config set MaxMemory 10 KB"), "OK");
    EXPECT_EQ(run("CONFIG SET maxmemory 4 kb extra"), "(error) Error: wrong number of arguments");
    EXPECT_TRUE(run("CONFIG SET maxmemory 18014398509481984kb").starts_with("(error)"));
    EXPECT_EQ(run("CONFIG SET maxmemory invalid"), "(error) Error: invalid value for maxmemory");
    EXPECT_EQ(run("CONFIG SET maxmemory 1 2"), "(error) Error: invalid value for maxmemory");
    EXPECT_EQ(run("CONFIG GET maxmemory"), "(integer) 10240");
    EXPECT_EQ(run("CONFIG GET other"), "(error) Error: unknown CONFIG GET parameter 'OTHER'");
    EXPECT_EQ(run("CONFIG SET other 1"), "(error) Error: unknown CONFIG SET parameter 'OTHER'");
}

TEST_F(DatabaseTest, GetSetReturnsOldValueAndPreservesItOnFailure) {
    EXPECT_EQ(run("GETSET key first"), "(nil)");
    EXPECT_EQ(run("GETSET key second"), "\"first\"");
    const auto usage = database.memory_usage();
    database.set_maxmemory(usage);

    EXPECT_TRUE(run("GETSET key " + std::string(4096, 'x')).starts_with("(error) OOM"));
    EXPECT_EQ(run("GET key"), "\"second\"");
    EXPECT_EQ(database.memory_usage(), usage);
}

TEST_F(DatabaseTest, StringReadsDistinguishWrongTypeFromMissingValue) {
    ASSERT_EQ(run("RPUSH items item"), "(integer) 1");
    for (const auto* command : {"GET items", "GETSET items text", "STRLEN items", "APPEND items text"}) {
        EXPECT_TRUE(run(command).starts_with("(error) WRONGTYPE")) << command;
    }

    EXPECT_EQ(run("MGET items missing"), "1) (nil)\n2) (nil)");
    EXPECT_EQ(run("LINDEX items 0"), "\"item\"");
}

TEST_F(DatabaseTest, FlushClearsUsageAndDeadlinesWhileKeepingTheLimit) {
    ASSERT_EQ(run("CONFIG SET maxmemory 1 mb"), "OK");
    ASSERT_EQ(run("SET key value"), "OK");
    ASSERT_EQ(run("EXPIRE key 3600"), "(true)");
    database.active_expire_cycle();

    ASSERT_TRUE(database.memory_usage("key"));
    EXPECT_EQ(run("MEMORY USAGE key"), "(integer) " + std::to_string(database.memory_usage("key")->bytes()));
    EXPECT_EQ(run("FLUSHDB"), "OK");
    EXPECT_EQ(database.size(), 0u);
    EXPECT_EQ(database.memory_usage().bytes(), 0u);
    EXPECT_FALSE(database.time_until_next_expiry());
    EXPECT_EQ(run("CONFIG GET maxmemory"), "(integer) 1048576");
}

} // namespace valstore::tests
