#include <gtest/gtest.h>

#include <string>

#include "database/commands/registry.hpp"

namespace {

using valstore::commands::CommandRegistry;
using valstore::commands::DefaultRegistry;
using valstore::commands::ReadCommand;
using valstore::commands::Reply;

struct StubCommand : ReadCommand<StubCommand> {
    static Reply Run(const valstore::storage::Storage<>&) {
        return Reply::Ok{};
    }
};

TEST(CommandRegistryTest, DispatchesRegisteredHandler) {
    CommandRegistry registry;
    registry.add<StubCommand>("GET");

    EXPECT_EQ(registry.find(""), nullptr);
    EXPECT_EQ(registry.find("get"), nullptr);
    EXPECT_EQ(registry.find("UNKNOWN"), nullptr);

    const auto* command = registry.find("GET");
    ASSERT_NE(command, nullptr);
    EXPECT_TRUE(command->read_only);

    valstore::storage::Storage<> storage;
    const auto reply = command->execute(storage, valstore::parser::Parser{{}});
    EXPECT_TRUE(reply.is<Reply::Ok>());
}

TEST(CommandRegistryTest, InstancesShareDefaultRegistry) {
    const auto& registry = DefaultRegistry();

    EXPECT_EQ(&registry, &DefaultRegistry());
    EXPECT_EQ(registry.find("GET"), DefaultRegistry().find("GET"));
}

TEST(CommandRegistryTest, AccessModeFollowsHandlerSignature) {
    const auto& registry = DefaultRegistry();
    const auto* read = registry.find("GEOSEARCH");
    const auto* write = registry.find("GEOSEARCHSTORE");

    ASSERT_NE(read, nullptr);
    ASSERT_NE(write, nullptr);
    EXPECT_TRUE(read->read_only);
    EXPECT_FALSE(write->read_only);
}

} // namespace
