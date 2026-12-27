#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "database/commands/detail/helpers.hpp"
#include "database/commands/detail/registration.hpp"

namespace valstore::commands::detail {
namespace {

struct SetCommand : Command<SetCommand, std::string_view, std::string> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, std::string value) {
        if (!TrySet(storage, key, storage::types::StringType{std::move(value)})) {
            return OutOfMemory();
        }

        return Reply::Ok{};
    }
};

struct GetCommand : ReadCommand<GetCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto lookup = TryPeek<storage::types::StringType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        if (!*lookup) {
            return Reply::Nil{};
        }

        return Reply::String{(*lookup)->data};
    }
};

struct AppendCommand : Command<AppendCommand, std::string_view, std::string_view> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, std::string_view value) {
        return ModifyValue<storage::types::StringType>(storage, key, [&](auto& string) {
            string.append(value);
            return Reply::Integer{static_cast<int64_t>(string.length())};
        });
    }
};

struct StrlenCommand : ReadCommand<StrlenCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto lookup = TryPeek<storage::types::StringType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        return Reply::Integer{*lookup ? static_cast<int64_t>((*lookup)->length()) : 0};
    }
};

struct MSetCommand : Command<MSetCommand, parser::StringArguments> {
    static Reply Run(storage::Storage<>& storage, parser::StringArguments pairs) {
        if (pairs.empty() || pairs.size() % 2 != 0) {
            return Reply::Error{"Error: wrong number of arguments for 'MSET'"};
        }

        storage::Storage<>::WriteBatch changes;
        changes.reserve(pairs.size() / 2);
        for (size_t index = 0; index < pairs.size(); index += 2) {
            auto key = std::string{pairs[index]};
            auto value = std::string{pairs[index + 1]};
            changes[std::move(key)] = storage::types::StringType{std::move(value)};
        }

        if (!storage.apply(std::move(changes))) {
            return OutOfMemory();
        }

        return Reply::Ok{};
    }
};

struct MGetCommand : ReadCommand<MGetCommand, parser::StringArguments> {
    static Reply Run(const storage::Storage<>& storage, parser::StringArguments keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'MGET'"};
        }

        std::vector<std::optional<std::string>> result;
        result.reserve(keys.size());

        for (auto key : keys) {
            auto lookup = TryPeek<storage::types::StringType>(storage, key);
            if (lookup && *lookup) {
                result.emplace_back((*lookup)->data);
            } else {
                result.emplace_back(std::nullopt);
            }
        }

        return Reply::Array{std::move(result)};
    }
};

struct GetSetCommand : Command<GetSetCommand, std::string_view, std::string> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, std::string value) {
        auto lookup = TryPeek<storage::types::StringType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        Reply previous = *lookup ? Reply{Reply::String{(*lookup)->data}} : Reply{Reply::Nil{}};
        if (!TrySet(storage, key, storage::types::StringType{std::move(value)})) {
            return OutOfMemory();
        }

        return previous;
    }
};

} // namespace

void RegisterStringCommands(CommandRegistry& registry) {
    registry.add<SetCommand>("SET");
    registry.add<GetCommand>("GET");
    registry.add<AppendCommand>("APPEND");
    registry.add<StrlenCommand>("STRLEN");
    registry.add<MSetCommand>("MSET");
    registry.add<MGetCommand>("MGET");
    registry.add<GetSetCommand>("GETSET");
}

} // namespace valstore::commands::detail
