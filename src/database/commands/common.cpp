#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "database/commands/detail/helpers.hpp"
#include "database/commands/detail/registration.hpp"
#include "database/commands/detail/key_pattern.hpp"

namespace valstore::commands::detail {
namespace {

struct ClearCommand : ReadCommand<ClearCommand> {
    static Reply Run(const storage::Storage<>&) {
        return Reply::Empty{};
    }
};

struct DelCommand : Command<DelCommand, parser::StringArguments> {
    static Reply Run(storage::Storage<>& storage, parser::StringArguments keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        int64_t deleted = 0;
        for (auto key : keys) {
            if (storage.erase(key)) {
                ++deleted;
            }
        }

        return Reply::Integer{deleted};
    }
};

struct ExistsCommand : ReadCommand<ExistsCommand, parser::StringArguments> {
    static Reply Run(const storage::Storage<>& storage, parser::StringArguments keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        int64_t count = 0;
        for (auto key : keys) {
            if (storage.exists(key)) {
                ++count;
            }
        }

        return Reply::Integer{count};
    }
};

struct TypeCommand : ReadCommand<TypeCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        return Reply::String{std::string{storage.type(key).value_or("none")}};
    }
};

struct KeysCommand : ReadCommand<KeysCommand, parser::StringArguments> {
    static Reply Run(const storage::Storage<>& storage, parser::StringArguments arguments) {
        if (arguments.size() > 1) return Reply::Error{"Error: wrong number of arguments"};
        if (arguments.empty() || arguments.front() == "*") {
            return Reply::Array{storage.keys<Reply::Array::Element>()};
        }

        const auto text = arguments.front();
        const KeyPattern pattern{text};
        if (pattern.is_literal()) {
            Reply::Array result;
            if (storage.exists(text)) result.elements.emplace_back(text);
            return result;
        }

        return Reply::Array{storage.keys<Reply::Array::Element>(pattern)};
    }
};

struct FlushDbCommand : Command<FlushDbCommand> {
    static Reply Run(storage::Storage<>& storage) {
        storage.flush();
        return Reply::Ok{};
    }
};

struct DbSizeCommand : ReadCommand<DbSizeCommand> {
    static Reply Run(const storage::Storage<>& storage) {
        return Reply::Integer{static_cast<int64_t>(storage.size())};
    }
};

struct ExpireCommand : Command<ExpireCommand, std::string_view, int> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, int seconds) {
        return Reply::Bool{storage.expire(key, std::chrono::seconds{seconds})};
    }
};

struct TtlCommand : ReadCommand<TtlCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto info = storage.ttl_info(key);
        if (!info.exists) {
            return Reply::Ttl{Reply::Ttl::State::Missing};
        }
        if (!info.remaining) {
            return Reply::Ttl{Reply::Ttl::State::Persistent};
        }

        return Reply::Integer{static_cast<int64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(*info.remaining).count())};
    }
};

class MemoryCommand : public ReadCommand<MemoryCommand, parser::Parser> {
public:
    static Reply Run(const storage::Storage<>& storage, parser::Parser parser) {
        auto subcommand = parser.next_keyword();
        if (!subcommand) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        if (*subcommand != "USAGE") {
            return Reply::Error{"Error: unknown subcommand '" + *subcommand + "'"};
        }

        auto key = parser.next<std::string_view>();
        if (!key || parser.has_more()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto memory = storage.memory_usage(*key);

        if (!memory) {
            return Reply::Nil{};
        }

        return Reply::Integer{static_cast<int64_t>(memory->bytes())};
    }
};

struct ConfigCommand : Command<ConfigCommand, parser::Parser> {
    static Reply Run(storage::Storage<>& storage, parser::Parser parser) {
        auto action = parser.next_keyword();
        if (!action) return Reply::Error{"Error: wrong number of arguments"};

        if (*action != "GET" && *action != "SET") {
            return Reply::Error{"Error: unknown CONFIG subcommand '" + *action + "'"};
        }

        auto parameter = parser.next_keyword();
        if (!parameter) return Reply::Error{"Error: wrong number of arguments"};

        if (*parameter != "MAXMEMORY") {
            return Reply::Error{"Error: unknown CONFIG " + *action + " parameter '" + *parameter + "'"};
        }

        if (*action == "GET") {
            if (parser.has_more()) return Reply::Error{"Error: wrong number of arguments"};
            return Reply::Integer{static_cast<int64_t>(storage.get_maxmemory().bytes())};
        }

        auto limit = parser.next<std::string_view>();
        if (!limit || parser.remaining() > 1) return Reply::Error{"Error: wrong number of arguments"};

        std::optional<std::string_view> unit;
        if (parser.has_more()) unit = *parser.next<std::string_view>();

        const auto memory = storage::ParseMemoryUnit(*limit, unit);
        if (!memory) return Reply::Error{"Error: invalid value for maxmemory"};

        storage.set_maxmemory(*memory);
        return Reply::Ok{};
    }
};

} // namespace

void RegisterCommonCommands(CommandRegistry& registry) {
    registry.add<DelCommand>("DEL");
    registry.add<ExistsCommand>("EXISTS");
    registry.add<TypeCommand>("TYPE");
    registry.add<KeysCommand>("KEYS");
    registry.add<FlushDbCommand>("FLUSHDB");
    registry.add<DbSizeCommand>("DBSIZE");
    registry.add<ExpireCommand>("EXPIRE");
    registry.add<TtlCommand>("TTL");
    registry.add<MemoryCommand>("MEMORY");
    registry.add<ConfigCommand>("CONFIG");
    registry.add<ClearCommand>("CLEAR");
}

} // namespace valstore::commands::detail
