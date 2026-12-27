#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "valstore/reply.hpp"
#include "database/storage/storage.hpp"
#include "database/storage/values/value.hpp"

namespace valstore::commands::detail {

inline constexpr std::string_view kWrongType =
    "WRONGTYPE Operation against a key holding the wrong kind of value";

inline Reply OutOfMemory() {
    return Reply::Error{"OOM command not allowed when used memory > 'maxmemory'"};
}

inline Reply ModifyErrorReply(storage::Storage<>::ModifyError error) {
    if (error == storage::Storage<>::ModifyError::WrongType) {
        return Reply::Error{std::string{kWrongType}};
    }

    return OutOfMemory();
}

template <storage::StoredType T, typename F>
inline Reply ModifyValue(storage::Storage<>& storage, std::string_view key, F&& operation) {
    auto result = storage.modify<T>(key, std::forward<F>(operation));
    if (result) {
        return std::move(*result);
    }

    return ModifyErrorReply(result.error());
}

template <storage::StoredType T>
inline std::expected<const T*, Reply> TryPeek(const storage::Storage<>& storage, std::string_view key) {
    auto* value = storage.peek(key);
    if (!value) {
        return nullptr;
    }
    if (auto* typed = std::get_if<T>(value)) {
        return typed;
    }

    return std::unexpected{Reply::Error{std::string{kWrongType}}};
}

template <storage::StoredType T>
inline bool TrySet(storage::Storage<>& storage, std::string_view key, T value) {
    return storage.set(key, storage::StorageValue{std::move(value)});
}

} // namespace valstore::commands::detail
