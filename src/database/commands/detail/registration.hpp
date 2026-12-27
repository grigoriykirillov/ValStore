#pragma once

#include "database/commands/registry.hpp"

namespace valstore::commands::detail {

void RegisterCommonCommands(CommandRegistry&);
void RegisterStringCommands(CommandRegistry&);
void RegisterListCommands(CommandRegistry&);
void RegisterSetCommands(CommandRegistry&);
void RegisterGeoCommands(CommandRegistry&);

} // namespace valstore::commands::detail
