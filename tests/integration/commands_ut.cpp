#include <string>
#include <string_view>
#include <vector>

#include "database_test.hpp"

namespace valstore::tests {
namespace {

constexpr auto kArity = "(error) Error: wrong number of arguments";
constexpr auto kWrongType = "(error) WRONGTYPE Operation against a key holding the wrong kind of value";

struct Query {
    std::string_view request;
    std::string_view expected;
};

struct CommandGroup {
    const char* name;
    std::vector<Query> queries;
};

class CommandTest : public DatabaseTest, public testing::WithParamInterface<CommandGroup> {};

TEST_P(CommandTest, ReturnsExpectedReplyAndPreservesStoredValue) {
    for (const auto& [request, expected] : GetParam().queries) {
        SCOPED_TRACE(std::string{request});
        database.clear();
        ASSERT_EQ(run("SET key original"), "OK");
        const auto memory = database.memory_usage();

        EXPECT_EQ(run(request), expected);
        EXPECT_EQ(run("GET key"), "\"original\"");
        EXPECT_EQ(database.size(), 1u);
        EXPECT_EQ(database.memory_usage(), memory);
    }
}

INSTANTIATE_TEST_SUITE_P(Contracts, CommandTest, testing::Values(
    CommandGroup{"InvalidKeyArguments", {
        {"", "(nil)"},
        {"bogus", "(error) Error: unknown command 'BOGUS'"},
        {"SET key", kArity},
        {"SET key ignored extra", kArity},
        {"DEL", kArity},
        {"EXISTS", kArity},
        {"KEYS key extra", kArity}
    }},
    CommandGroup{"InvalidDeadlineAndDeadlineOverflow", {
        {"EXPIRE key later", "(error) Error: value has invalid type"},
        {"EXPIRE key 2147483648", "(error) Error: out of range"}
    }},
    CommandGroup{"InvalidMemoryQueries", {
        {"MEMORY", kArity},
        {"MEMORY usage", kArity},
        {"MEMORY bad", "(error) Error: unknown subcommand 'BAD'"}
    }},
    CommandGroup{"InvalidConfiguration", {
        {"CONFIG", kArity},
        {"CONFIG bad", "(error) Error: unknown CONFIG subcommand 'BAD'"},
        {"CONFIG GET", kArity},
        {"CONFIG GET maxmemory extra", kArity},
        {"CONFIG SET maxmemory", kArity}
    }},
    CommandGroup{"IncompleteGeoAdd", {
        {"GEOADD", kArity},
        {"GEOADD key word 1 home", kArity},
        {"GEOADD key 0 0", "(error) Error: wrong number of arguments for 'GEOADD'"}
    }},
    CommandGroup{"InvalidDistanceAndSearch", {
        {"GEODIST key home", kArity},
        {"GEODIST key a b cm", "(error) Error: unsupported unit provided"},
        {"GEODIST key a b km extra", kArity},
        {"GEOSEARCH", kArity},
        {"GEOSEARCHSTORE key", kArity}
    }},
    CommandGroup{"MissingArguments", {
        {"LINSERT", kArity},
        {"MGET", "(error) Error: wrong number of arguments for 'MGET'"},
        {"LPUSH key", kArity},
        {"RPOP", kArity}
    }},
    CommandGroup{"InvalidInsertSyntax", {
        {"LINSERT key", kArity},
        {"LINSERT key near a b", "(error) Error: syntax error"},
        {"LINSERT key before", kArity},
        {"LINSERT key after x", kArity},
        {"LINSERT key after x y z", kArity}
    }},
    CommandGroup{"MissingSetOperands", {
        {"SADD key", "(error) Error: wrong number of arguments for 'SADD'"},
        {"SREM key", "(error) Error: wrong number of arguments for 'SREM'"},
        {"SUNION", "(error) Error: wrong number of arguments for 'SUNION'"},
        {"SINTER", "(error) Error: wrong number of arguments for 'SINTER'"},
        {"SDIFF", "(error) Error: wrong number of arguments for 'SDIFF'"}
    }},
    CommandGroup{"ListCommandsRejectStrings", {
        {"RPUSH key a", kWrongType},
        {"LPOP key", kWrongType},
        {"RPOP key 2", kWrongType},
        {"LLEN key", kWrongType},
        {"LINDEX key 0", kWrongType},
        {"LRANGE key 0 -1", kWrongType},
        {"LSET key 0 replaced", kWrongType},
        {"LINSERT key before original x", kWrongType}
    }},
    CommandGroup{"SetCommandsRejectStrings", {
        {"SADD key a", kWrongType},
        {"SREM key a", kWrongType},
        {"SMOVE key destination a", kWrongType},
        {"SMEMBERS key", kWrongType},
        {"SISMEMBER key a", kWrongType},
        {"SCARD key", kWrongType}
    }},
    CommandGroup{"GeoCommandsRejectStrings", {
        {"GEOADD key 0 0 home", kWrongType},
        {"GEOPOS key home", kWrongType},
        {"GEOCOORDS key home", kWrongType},
        {"GEOKEYS key", kWrongType},
        {"GEODIST key home park", kWrongType},
        {"GEOSEARCH key FROMLONLAT 0 0 BYRADIUS 1 km", kWrongType}
    }},
    CommandGroup{"ReadOnlyCommands", {
        {"CLEAR", "\r"},
        {"EXISTS key missing key", "(integer) 2"}
    }},
    CommandGroup{"KeyPatterns", {
        {"KEYS z?y", "(empty array)"},
        {"KEYS missing", "(empty array)"},
        {"KEYS ke*", "1) \"key\""},
        {"KEYS *ey", "1) \"key\""},
        {"KEYS ?e?", "1) \"key\""},
        {"KEYS", "1) \"key\""}
    }},
    CommandGroup{"MissingString", {
        {"MEMORY USAGE missing", "(nil)"},
        {"STRLEN missing", "(integer) 0"}
    }},
    CommandGroup{"MissingList", {
        {"LLEN missing", "(integer) 0"},
        {"LINDEX missing 0", "(nil)"},
        {"LRANGE missing 0 -1", "(empty array)"},
        {"LSET missing 0 value", "(error) Error: no such key"},
        {"LINSERT missing after x y", "(integer) 0"}
    }},
    CommandGroup{"MissingSetAndGeoIndex", {
        {"SISMEMBER missing item", "(false)"},
        {"GEOCOORDS missing home", "(nil)"},
        {"GEOKEYS missing", "(empty array)"},
        {"GEODIST missing home park", "(nil)"}
    }}
), [](const auto& test) { return test.param.name; });

} // namespace
} // namespace valstore::tests
