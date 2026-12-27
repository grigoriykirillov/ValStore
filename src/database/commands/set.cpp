#include <algorithm>
#include <cstdint>
#include <expected>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "containers/hash_map/hashmap.hpp"
#include "database/commands/detail/helpers.hpp"
#include "database/commands/detail/registration.hpp"

namespace valstore::commands::detail {
namespace {

struct SAddCommand : Command<SAddCommand, std::string_view, parser::StringArguments> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, parser::StringArguments members) {
        if (members.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'SADD'"};
        }

        auto added = storage.add_members(key, members);
        if (!added) {
            return ModifyErrorReply(added.error());
        }

        return Reply::Integer{static_cast<int64_t>(*added)};
    }
};

struct SRemCommand : Command<SRemCommand, std::string_view, parser::StringArguments> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, parser::StringArguments members) {
        if (members.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'SREM'"};
        }

        auto removed = storage.remove_members(key, members);
        if (!removed) {
            return ModifyErrorReply(removed.error());
        }

        return Reply::Integer{static_cast<int64_t>(*removed)};
    }
};

struct SIsMemberCommand : ReadCommand<SIsMemberCommand, std::string_view, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key, std::string_view member) {
        auto lookup = TryPeek<storage::types::SetType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        return Reply::Bool{*lookup && (*lookup)->is_member(member)};
    }
};

using Set = storage::types::SetType;
using SetKeys = parser::StringArguments;
using MemberViews = hashmap::HashMap<std::string_view, std::monostate>;

template <std::ranges::sized_range Members>
Reply MemberReply(Members&& members) {
    Reply::Array result;
    result.elements.reserve(std::ranges::size(members));
    for (const auto& member : members) {
        result.elements.emplace_back(member);
    }

    return result;
}

struct SMembersCommand : ReadCommand<SMembersCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto lookup = TryPeek<Set>(storage, key);
        if (!lookup) return lookup.error();
        if (!*lookup) return Reply::Array{};

        return MemberReply((*lookup)->member_names());
    }
};

struct SCardCommand : ReadCommand<SCardCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto lookup = TryPeek<storage::types::SetType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        return Reply::Integer{*lookup ? static_cast<int64_t>((*lookup)->size()) : 0};
    }
};

struct SUnionCommand : ReadCommand<SUnionCommand, SetKeys> {
    static Reply Run(const storage::Storage<>& storage, const SetKeys& keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'SUNION'"};
        }

        MemberViews members;
        for (auto key : keys) {
            auto lookup = TryPeek<Set>(storage, key);
            if (!lookup) return lookup.error();
            if (!*lookup) continue;

            for (const auto& member : (*lookup)->member_names()) {
                members.emplace(member, std::monostate{});
            }
        }

        return MemberReply(std::views::keys(members));
    }
};

std::expected<std::vector<const Set*>, Reply> LookupSets(const storage::Storage<>& storage,
    const SetKeys& keys)
{
    std::vector<const Set*> sets;
    sets.reserve(keys.size());
    for (auto key : keys) {
        auto result = TryPeek<Set>(storage, key);
        if (!result) return std::unexpected{result.error()};
        sets.push_back(*result);
    }

    return sets;
}

struct SInterCommand : ReadCommand<SInterCommand, SetKeys> {
    static Reply Run(const storage::Storage<>& storage, const SetKeys& keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'SINTER'"};
        }

        auto sets = LookupSets(storage, keys);
        if (!sets) return sets.error();

        MemberViews matches;
        Set::visit_intersection(*sets, [&](std::string_view member) {
            matches.emplace(member, std::monostate{});
        });

        return MemberReply(std::views::keys(matches));
    }
};

struct SDiffCommand : ReadCommand<SDiffCommand, SetKeys> {
    static Reply Run(const storage::Storage<>& storage, const SetKeys& keys) {
        if (keys.empty()) {
            return Reply::Error{"Error: wrong number of arguments for 'SDIFF'"};
        }

        auto sets = LookupSets(storage, keys);
        if (!sets) return sets.error();
        if (!sets->front()) return Reply::Array{};

        std::erase(*sets, nullptr);
        const auto others = std::span{*sets}.subspan(1);
        if (std::ranges::contains(others, sets->front())) return Reply::Array{};

        Reply::Array result;
        for (const auto& member : sets->front()->member_names()) {
            if (std::ranges::none_of(others, [&](const Set* set) { return set->is_member(member); })) {
                result.elements.emplace_back(member);
            }
        }

        return result;
    }
};

struct SMoveCommand : Command<SMoveCommand, std::string_view, std::string_view, std::string_view> {
    static Reply Run(storage::Storage<>& storage, std::string_view source, std::string_view destination,
        std::string_view member)
    {
        auto moved = storage.move_member(source, destination, member);
        if (!moved) return ModifyErrorReply(moved.error());

        return Reply::Bool{*moved};
    }
};

} // namespace

void RegisterSetCommands(CommandRegistry& registry) {
    registry.add<SAddCommand>("SADD");
    registry.add<SRemCommand>("SREM");
    registry.add<SIsMemberCommand>("SISMEMBER");
    registry.add<SMembersCommand>("SMEMBERS");
    registry.add<SCardCommand>("SCARD");
    registry.add<SUnionCommand>("SUNION");
    registry.add<SInterCommand>("SINTER");
    registry.add<SDiffCommand>("SDIFF");
    registry.add<SMoveCommand>("SMOVE");
}

} // namespace valstore::commands::detail
