#include "database/commands/registry.hpp"

#include "database/commands/detail/registration.hpp"

namespace valstore::commands {

const CommandRegistry& DefaultRegistry() {
    static const CommandRegistry registry = [] {
        CommandRegistry commands;
        detail::RegisterCommonCommands(commands);
        detail::RegisterStringCommands(commands);
        detail::RegisterListCommands(commands);
        detail::RegisterSetCommands(commands);
        detail::RegisterGeoCommands(commands);

        return commands;
    }();

    return registry;
}

} // namespace valstore::commands
