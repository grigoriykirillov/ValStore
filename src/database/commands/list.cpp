#include <cstdint>
#include <string>
#include <utility>

#include "database/commands/detail/helpers.hpp"
#include "database/commands/detail/registration.hpp"

namespace valstore::commands::detail {
namespace {

using ListEnd = storage::Storage<>::ListEnd;
using ListEditError = storage::Storage<>::ListEditError;

Reply ListEditFailure(ListEditError error) {
    switch (error) {
        case ListEditError::WrongType: return Reply::Error{std::string{kWrongType}};
        case ListEditError::MissingKey: return Reply::Error{"Error: no such key"};
        case ListEditError::IndexOutOfRange: return Reply::Error{"Error: index out of range"};
        case ListEditError::MissingPivot: return Reply::Integer{-1};
        case ListEditError::OutOfMemory: return OutOfMemory();
    }

    std::unreachable();
}

template <ListEnd End>
struct PushCommand : Command<PushCommand<End>, std::string_view, parser::StringArguments> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, parser::StringArguments values) {
        if (values.empty()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto size = storage.push(key, End, values);
        if (!size) {
            return ModifyErrorReply(size.error());
        }

        return Reply::Integer{static_cast<int64_t>(*size)};
    }
};

using LPushCommand = PushCommand<ListEnd::Left>;
using RPushCommand = PushCommand<ListEnd::Right>;

template <ListEnd End>
class PopCommand : public Command<PopCommand<End>, parser::Parser> {
public:
    static Reply Run(storage::Storage<>& storage, parser::Parser parser) {
        auto key = parser.next<std::string_view>();
        if (!key || parser.remaining() > 1) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        if (parser.has_more()) {
            auto requested_count = parser.next<int>();
            if (!requested_count) {
                return Reply::Error{std::string{ParseErrorMessage(requested_count.error())}};
            }
            if (*requested_count < 0) {
                return Reply::Error{"Error: value is not an integer or out of range"};
            }

            const auto count = static_cast<size_t>(*requested_count);
            auto items = storage.pop<Reply::Array::Element>(*key, End, count);
            if (!items) {
                return ModifyErrorReply(items.error());
            }

            return Reply::Array{std::move(*items)};
        }

        auto item = storage.pop(*key, End);
        if (!item) {
            return ModifyErrorReply(item.error());
        }
        if (!*item) {
            return Reply::Nil{};
        }

        return Reply::String{std::move(**item)};
    }
};

using LPopCommand = PopCommand<ListEnd::Left>;
using RPopCommand = PopCommand<ListEnd::Right>;

struct LLenCommand : ReadCommand<LLenCommand, std::string_view> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key) {
        auto lookup = TryPeek<storage::types::ListType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        return Reply::Integer{*lookup ? static_cast<int64_t>((*lookup)->size()) : 0};
    }
};

struct LRangeCommand : ReadCommand<LRangeCommand, std::string_view, int, int> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key, int start, int stop) {
        auto lookup = TryPeek<storage::types::ListType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        if (!*lookup) {
            return Reply::Array{};
        }

        return Reply::Array{(*lookup)->range<Reply::Array::Element>(start, stop)};
    }
};

struct LIndexCommand : ReadCommand<LIndexCommand, std::string_view, int> {
    static Reply Run(const storage::Storage<>& storage, std::string_view key, int index) {
        auto lookup = TryPeek<storage::types::ListType>(storage, key);
        if (!lookup) {
            return lookup.error();
        }

        if (!*lookup) {
            return Reply::Nil{};
        }

        auto item = (*lookup)->index(static_cast<int64_t>(index));
        if (!item) {
            return Reply::Nil{};
        }

        return Reply::String{std::move(*item)};
    }
};

struct LSetCommand : Command<LSetCommand, std::string_view, int, std::string_view> {
    static Reply Run(storage::Storage<>& storage, std::string_view key, int index, std::string_view value) {
        auto result = storage.set_list_item(key, index, value);
        if (!result) return ListEditFailure(result.error());

        return Reply::Ok{};
    }
};

class LInsertCommand : public Command<LInsertCommand, parser::Parser> {
public:
    static Reply Run(storage::Storage<>& storage, parser::Parser parser) {
        auto key = parser.next<std::string_view>();
        if (!key) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto placement = parser.next_keyword();
        if (!placement) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        if (*placement != "BEFORE" && *placement != "AFTER") {
            return Reply::Error{"Error: syntax error"};
        }

        auto pivot = parser.next<std::string_view>();
        if (!pivot) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto value = parser.next<std::string_view>();
        if (!value || parser.has_more()) {
            return Reply::Error{"Error: wrong number of arguments"};
        }

        auto result = storage.insert_list_item(*key, *placement == "BEFORE", *pivot, *value);
        if (!result) {
            if (result.error() == ListEditError::MissingKey) return Reply::Integer{0};
            return ListEditFailure(result.error());
        }

        return Reply::Integer{static_cast<int64_t>(*result)};
    }
};

} // namespace

void RegisterListCommands(CommandRegistry& registry) {
    registry.add<LPushCommand>("LPUSH");
    registry.add<RPushCommand>("RPUSH");
    registry.add<LPopCommand>("LPOP");
    registry.add<RPopCommand>("RPOP");
    registry.add<LLenCommand>("LLEN");
    registry.add<LRangeCommand>("LRANGE");
    registry.add<LIndexCommand>("LINDEX");
    registry.add<LSetCommand>("LSET");
    registry.add<LInsertCommand>("LINSERT");
}

} // namespace valstore::commands::detail
