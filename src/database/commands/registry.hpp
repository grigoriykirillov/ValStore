#pragma once

#include <string>
#include <string_view>
#include <utility>

#include "containers/hash_map/hashmap.hpp"
#include "database/commands/command.hpp"

namespace valstore::commands {

class CommandRegistry {
public:
    struct Handler {
        bool read_only;
        Reply (*execute)(storage::Storage<>&, parser::Parser);
    };

    template <typename CommandType>
    void add(std::string name) {
        commands_.emplace(std::move(name), Handler{CommandType::kReadOnly, CommandType::Execute});
    }

    [[nodiscard]] const Handler* find(std::string_view name) const {
        const auto position = commands_.find(name);
        return position == commands_.end() ? nullptr : &position->second;
    }

private:
    hashmap::HashMap<std::string, Handler> commands_;
};

const CommandRegistry& DefaultRegistry();

} // namespace valstore::commands
