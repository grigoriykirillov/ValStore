#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "cli/cli_parser.hpp"

namespace valstore::tests {
namespace {

struct OptionCase {
    const char* name;
    std::vector<std::string> arguments;
    std::optional<uint16_t> port;
    size_t bytes = 0;
    bool help = false;
    std::string error{};
    std::chrono::seconds timeout{300};
};

class CliOptionsTest : public testing::TestWithParam<OptionCase> {};

TEST_P(CliOptionsTest, ParsesArgumentsBeforeStartingSession) {
    const auto& options = GetParam();
    std::string executable = "valstore";
    auto arguments = options.arguments;
    std::vector<char*> argv{executable.data()};
    for (auto& argument : arguments) argv.push_back(argument.data());
    argv.push_back(nullptr);

    const cli::CliParser parser{static_cast<int>(argv.size() - 1), argv.data()};

    EXPECT_EQ(parser.valid(), options.error.empty());
    EXPECT_EQ(parser.error(), options.error);
    const auto server = parser.server_config();
    ASSERT_EQ(server.has_value(), options.port.has_value());
    if (server) {
        EXPECT_EQ(server->port, *options.port);
        EXPECT_EQ(server->timeout, options.timeout);
    }

    EXPECT_EQ(parser.maxmemory().bytes(), options.bytes);
    EXPECT_EQ(parser.need_help(), options.help);
}

INSTANTIATE_TEST_SUITE_P(Startup, CliOptionsTest, testing::Values(
    OptionCase{"Console", {}, {}},
    OptionCase{"Help", {"--help"}, {}, 0, true},
    OptionCase{"ShortHelp", {"-h"}, {}, 0, true},
    OptionCase{"MaximumPort", {"--port", "65535"}, 65535},
    OptionCase{"Timeout", {"--timeout", "60", "-p", "6379"}, 6379, 0, false, {}, std::chrono::seconds{60}},
    OptionCase{"NoTimeout", {"-p", "6379", "--timeout", "0"}, 6379, 0, false, {}, std::chrono::seconds::zero()},
    OptionCase{"MissingTimeout", {"--timeout"}, {}, 0, false, "Error: --timeout requires a value"},
    OptionCase{"NegativeTimeout", {"--timeout", "-1"}, {}, 0, false, "Error: invalid --timeout value: -1"},
    OptionCase{"TimeoutOverflow", {"--timeout", "4294968"}, {}, 0, false, "Error: invalid --timeout value: 4294968"},
    OptionCase{"SeparateUnit", {"-p", "6379", "-m", "2", "mb"}, 6379, 2 * 1024 * 1024},
    OptionCase{"AttachedUnit", {"--maxmemory", "4kb", "--port", "1"}, 1, 4096},
    OptionCase{"Gigabyte", {"-m", "1", "gb"}, {}, 1024 * 1024 * 1024},
    OptionCase{"Bytes", {"-m", "12", "b"}, {}, 12},
    OptionCase{"InvalidSuffix", {"-m", "1mx"}, {}, 0, false, "Error: invalid --maxmemory value: 1mx"},
    OptionCase{"MissingPort", {"-p"}, {}, 0, false, "Error: --port requires a value"},
    OptionCase{"PortOverflow", {"-p", "65536"}, {}, 0, false, "Error: invalid --port value: 65536"},
    OptionCase{"PortSuffix", {"-p", "1a"}, {}, 0, false, "Error: invalid --port value: 1a"},
    OptionCase{"MissingLimit", {"-m"}, {}, 0, false, "Error: --maxmemory requires a value"},
    OptionCase{"UnknownUnit", {"-m", "5tb"}, {}, 0, false, "Error: invalid --maxmemory value: 5tb"},
    OptionCase{"UnknownOption", {"--other"}, {}, 0, false, "Error: unknown option: --other"}
), [](const auto& test) { return test.param.name; });

} // namespace
} // namespace valstore::tests
