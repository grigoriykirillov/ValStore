#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "containers/hash_map/hashmap.hpp"
#include "database/storage/memory/memory_tracker.hpp"
#include "database/storage/values/value.hpp"
#include "database/storage/expiration/ttl_manager.hpp"

namespace valstore::storage {

template <Clock ClockType = SteadyClock>
class Storage {
public:
    using duration = typename TTLManager<ClockType>::duration;
    using time_point = typename TTLManager<ClockType>::time_point;
    using WriteBatch = hashmap::HashMap<std::string, std::optional<StorageValue>>;

    enum class ModifyError { WrongType, OutOfMemory };
    enum class ListEnd { Left, Right };
    enum class ListEditError { MissingKey, WrongType, IndexOutOfRange, MissingPivot, OutOfMemory };
    using ListEditResult = std::expected<size_t, ListEditError>;

    struct TtlInfo {
        bool exists;
        std::optional<duration> remaining;
    };

    explicit Storage(MemoryUnit memory_limit = {}) : memory_tracker_(memory_limit) {}

    bool set(std::string_view key, StorageValue value, std::optional<duration> ttl = std::nullopt) {
        std::optional<time_point> expiry = ttl
            ? std::make_optional(TTLManager<ClockType>::make_expiry(*ttl))
            : std::nullopt;
        return write(key, std::move(value), expiry, false);
    }

    bool update(std::string_view key, StorageValue value) {
        return write(key, std::move(value), std::nullopt, true);
    }

    template <StoredType T, std::invocable<T&> F>
    auto modify(std::string_view key, F&& operation)
        -> std::expected<std::invoke_result_t<F, T&>, ModifyError>
    {
        return modify_impl<T, Mutation::General>(key, std::forward<F>(operation));
    }

    template <StringRange Members>
    std::expected<size_t, ModifyError> add_members(std::string_view key, Members&& members) {
        return modify_impl<types::SetType, Mutation::Insertion>(key, [&](types::SetType& set) {
            size_t added = 0;
            for (auto&& member : members) {
                added += set.add(std::string{std::forward<decltype(member)>(member)});
            }

            return added;
        }, members);
    }

    template <StringInputRange Members>
    std::expected<size_t, ModifyError> remove_members(std::string_view key, Members&& members) {
        return modify_impl<types::SetType, Mutation::Removal>(key, [&](types::SetType& set) {
            size_t removed = 0;
            for (auto&& member : members) {
                removed += set.remove(member);
            }

            return removed;
        });
    }

    std::expected<bool, ModifyError> move_member(std::string_view source_key, std::string_view destination_key,
        std::string_view member)
    {
        auto source = store_.find(source_key);
        if (source == store_.end() || !is_alive(source->second)) return false;

        auto* source_set = std::get_if<types::SetType>(&source->second.value);
        if (!source_set) return std::unexpected{ModifyError::WrongType};
        if (!source_set->is_member(member)) return false;
        if (source_key == destination_key) return true;

        const bool remove_source = source_set->size() == 1;
        const size_t released = remove_source ? entry_bytes(source->first, source->second)
                                              : types::SetType::member_cost(member);

        auto destination = store_.find(destination_key);
        if (destination == store_.end() || !is_alive(destination->second)) {
            types::SetType created;
            created.add(std::string{member});
            if (!write(destination_key, std::move(created), std::nullopt, false, released)) {
                return std::unexpected{ModifyError::OutOfMemory};
            }

            source = store_.find(source_key);
        } else {
            auto* destination_set = std::get_if<types::SetType>(&destination->second.value);
            if (!destination_set) return std::unexpected{ModifyError::WrongType};
            if (memory_tracker_.has_limit() &&
                !destination_set->can_append(std::array{member}, memory_tracker_.available_bytes() + released)) {
                return std::unexpected{ModifyError::OutOfMemory};
            }

            const size_t previous = GetBytes(*destination_set);
            destination_set->add(std::string{member});
            memory_tracker_.try_resize(released, GetBytes(*destination_set) - previous);
        }

        if (remove_source) {
            ttl_.cancel(source->second.expires_at);
            store_.erase(source);
        } else {
            std::get<types::SetType>(source->second.value).remove(member);
        }

        return true;
    }

    template <StringRange Values>
    std::expected<size_t, ModifyError> push(std::string_view key, ListEnd end, Values&& values) {
        return modify_impl<types::ListType, Mutation::Insertion>(key, [&](types::ListType& list) {
            for (auto&& item : values) {
                const std::string_view value = item;
                if (end == ListEnd::Left) {
                    list.l_push(value);
                } else {
                    list.r_push(value);
                }
            }

            return list.size();
        }, values);
    }

    std::expected<std::optional<std::string>, ModifyError> pop(std::string_view key, ListEnd end) {
        return modify_impl<types::ListType, Mutation::Removal>(key, [end](types::ListType& list) {
            return end == ListEnd::Left ? list.l_pop() : list.r_pop();
        });
    }

    template <StringResultElement Element = std::string>
    std::expected<std::vector<Element>, ModifyError> pop(std::string_view key, ListEnd end, size_t count) {
        return modify_impl<types::ListType, Mutation::Removal>(key, [end, count](types::ListType& list) {
            return end == ListEnd::Left ? list.l_pop<Element>(count) : list.r_pop<Element>(count);
        });
    }

    ListEditResult set_list_item(std::string_view key, int64_t index, std::string_view value) {
        return edit_list(key, [&](types::ListType& list) -> ListEditResult {
            if (memory_tracker_.has_limit()) {
                const auto previous_size = list.item_size(index);
                if (!previous_size) return std::unexpected{ListEditError::IndexOutOfRange};

                if (value.size() > *previous_size && value.size() - *previous_size > memory_tracker_.available_bytes()) {
                    return std::unexpected{ListEditError::OutOfMemory};
                }
            }

            if (!list.set(index, value)) return std::unexpected{ListEditError::IndexOutOfRange};
            return list.size();
        });
    }

    ListEditResult insert_list_item(std::string_view key, bool before, std::string_view pivot, std::string_view value) {
        return edit_list(key, [&](types::ListType& list) -> ListEditResult {
            if (memory_tracker_.has_limit() &&
                !list.can_append(std::views::single(value), memory_tracker_.available_bytes())) {
                if (!list.contains(pivot)) {
                    return std::unexpected{ListEditError::MissingPivot};
                }

                return std::unexpected{ListEditError::OutOfMemory};
            }

            const auto size = list.insert(before, pivot, value);
            if (!size) return std::unexpected{ListEditError::MissingPivot};

            return *size;
        });
    }

    bool apply(WriteBatch changes, bool keep_ttl = false) {
        size_t old_bytes = 0;
        size_t new_bytes = 0;

        for (const auto& [key, value] : changes) {
            auto position = store_.find(key);
            if (position != store_.end()) {
                old_bytes += entry_bytes(position->first, position->second);
            }
            if (value) {
                const auto& stored_key = position == store_.end() ? key : position->first;
                new_bytes += entry_bytes(stored_key, Bytes(*value));
            }
        }

        if (!memory_tracker_.try_resize(old_bytes, new_bytes)) {
            return false;
        }

        for (auto& [key, value] : changes) {
            auto position = store_.find(key);
            if (!value) {
                if (position != store_.end()) {
                    ttl_.cancel(position->second.expires_at);
                    store_.erase(position);
                }
            } else if (position == store_.end()) {
                store_.insert({std::move(key), Entry{std::move(*value), {}}});
            } else {
                position->second.value = std::move(*value);
                if (!keep_ttl || !is_alive(position->second)) {
                    ttl_.cancel(position->second.expires_at);
                }
            }
        }

        return true;
    }

    [[nodiscard]] std::optional<StorageValue> get(std::string_view key) const {
        const auto* value = peek(key);
        return value ? std::optional{*value} : std::nullopt;
    }

    [[nodiscard]] const StorageValue* peek(std::string_view key) const {
        auto position = find_alive(key);
        return position == store_.cend() ? nullptr : &position->second.value;
    }

    [[nodiscard]] std::optional<StorageValue> take(std::string_view key) {
        auto position = store_.find(key);
        if (position == store_.end() || !is_alive(position->second)) {
            return std::nullopt;
        }
        const size_t bytes = entry_bytes(position->first, position->second);
        StorageValue value = std::move(position->second.value);
        erase_entry(position, bytes);

        return value;
    }

    bool erase(std::string_view key) {
        auto position = store_.find(key);
        if (position == store_.end()) {
            return false;
        }
        erase_entry(position, entry_bytes(position->first, position->second));

        return true;
    }

    [[nodiscard]] bool exists(std::string_view key) const {
        return find_alive(key) != store_.cend();
    }

    [[nodiscard]] std::optional<std::string_view> type(std::string_view key) const {
        auto position = find_alive(key);
        if (position == store_.cend()) {
            return std::nullopt;
        }

        return TypeName(position->second.value);
    }

    [[nodiscard]] std::optional<MemoryUnit> memory_usage(std::string_view key) const {
        auto position = find_alive(key);
        if (position == store_.cend()) {
            return std::nullopt;
        }

        return MemoryUnit{entry_bytes(position->first, position->second)};
    }

    [[nodiscard]] MemoryUnit memory_usage() const noexcept {
        return memory_tracker_.usage();
    }

    bool expire(std::string_view key, duration ttl) {
        auto position = store_.find(key);
        if (position == store_.end() || !is_alive(position->second)) {
            return false;
        }

        if (ttl <= duration::zero()) {
            erase_entry(position, entry_bytes(position->first, position->second));
            return true;
        }

        auto expiry = TTLManager<ClockType>::make_expiry(ttl);
        ttl_.replace(position->first, position->second.expires_at, expiry);

        return true;
    }

    [[nodiscard]] std::optional<duration> remaining_ttl(std::string_view key) const {
        return ttl_info(key).remaining;
    }

    [[nodiscard]] TtlInfo ttl_info(std::string_view key) const {
        auto position = store_.find(key);
        if (position == store_.cend()) {
            return {false, std::nullopt};
        }

        if (!position->second.expires_at) {
            return {true, std::nullopt};
        }

        const auto remaining = TTLManager<ClockType>::remaining(*position->second.expires_at);
        if (remaining <= duration::zero()) {
            return {false, std::nullopt};
        }

        return {true, remaining};
    }

    template <StringResultElement Element = std::string>
    [[nodiscard]] std::vector<Element> keys() const {
        return keys<Element>([](std::string_view) { return true; });
    }

    template <StringResultElement Element = std::string, std::predicate<std::string_view> Predicate>
    [[nodiscard]] std::vector<Element> keys(Predicate predicate) const {
        const auto now = ClockType::now();
        std::vector<Element> result;
        for (const auto& [key, entry] : store_) {
            if (is_alive_at(entry, now) && predicate(std::string_view{key})) {
                result.emplace_back(key);
            }
        }

        return result;
    }

    [[nodiscard]] size_t size() const {
        return store_.size();
    }

    void flush() {
        store_.clear();
        memory_tracker_.clear();
        ttl_.clear();
    }

    [[nodiscard]] std::optional<time_point> next_expiry() const noexcept {
        return ttl_.next_deadline();
    }

    [[nodiscard]] std::optional<duration> time_until_next_expiry() const noexcept {
        return ttl_.next_delay();
    }

    void set_maxmemory(MemoryUnit limit) noexcept {
        memory_tracker_.set_limit(limit);
    }

    [[nodiscard]] MemoryUnit get_maxmemory() const noexcept {
        return memory_tracker_.limit();
    }

    void active_expire_cycle() {
        ttl_.expire_due([&](const std::string& key) {
            auto position = store_.find(key);
            memory_tracker_.remove(MemoryUnit{entry_bytes(position->first, position->second)});
            store_.erase(position);
        });
    }

private:
    struct Entry {
        StorageValue value;
        typename TTLManager<ClockType>::Expiration expires_at;
    };

    enum class Mutation { General, Insertion, Removal };

    using EntryMap = hashmap::HashMap<std::string, Entry>;

    EntryMap store_;
    MemoryTracker memory_tracker_;
    TTLManager<ClockType> ttl_;

    template <typename Edit>
    ListEditResult edit_list(std::string_view key, Edit edit) {
        auto position = store_.find(key);
        if (position == store_.end() || !is_alive(position->second)) {
            return std::unexpected{ListEditError::MissingKey};
        }

        auto* list = std::get_if<types::ListType>(&position->second.value);
        if (!list) return std::unexpected{ListEditError::WrongType};
        if (list->empty()) return std::unexpected{ListEditError::MissingKey};

        const size_t old_bytes = GetBytes(*list);
        auto result = edit(*list);
        if (result) {
            memory_tracker_.try_resize(old_bytes, GetBytes(*list));
        }

        return result;
    }

    template <StoredType T, Mutation mutation, std::invocable<T&> F, typename Values = std::nullptr_t>
    auto modify_impl(std::string_view key, F&& operation, Values&& values = nullptr)
        -> std::expected<std::invoke_result_t<F, T&>, ModifyError>
    {
        auto position = store_.find(key);
        T* current = nullptr;
        if (position != store_.end() && is_alive(position->second)) {
            current = std::get_if<T>(&position->second.value);
            if (!current) {
                return std::unexpected{ModifyError::WrongType};
            }
        }

        std::optional<T> staged;
        if constexpr (mutation == Mutation::Removal) {
            if (!current) {
                return std::invoke_result_t<F, T&>{};
            }
        } else if (!current) {
            staged.emplace();
        } else if (memory_tracker_.has_limit()) {
            if constexpr (mutation == Mutation::Insertion) {
                if (!current->can_append(values, memory_tracker_.available_bytes())) {
                    return std::unexpected{ModifyError::OutOfMemory};
                }
            } else {
                staged.emplace(*current);
            }
        }

        auto& value = staged ? *staged : *current;
        const size_t old_bytes = current ? GetBytes(*current) : 0;
        auto result = std::invoke(std::forward<F>(operation), value);

        if constexpr (!std::same_as<T, types::StringType>) {
            if (value.empty()) {
                if (current) {
                    erase_entry(position, entry_bytes(position->first, old_bytes));
                }

                return result;
            }
        }

        if (staged) {
            if (!write(key, std::move(value), std::nullopt, true)) {
                return std::unexpected{ModifyError::OutOfMemory};
            }
        } else {
            memory_tracker_.try_resize(old_bytes, GetBytes(value));
        }

        return result;
    }

    bool write(std::string_view key, StorageValue value, std::optional<time_point> expiry, bool keep_ttl,
        size_t released_bytes = 0)
    {
        auto position = store_.find(key);
        if (position != store_.end()) {
            const size_t old_bytes = entry_bytes(position->first, position->second);
            const size_t new_bytes = entry_bytes(position->first, Bytes(value));

            if (!memory_tracker_.try_resize(old_bytes + released_bytes, new_bytes)) {
                return false;
            }

            auto& current_expiry = position->second.expires_at;
            if (expiry) {
                ttl_.replace(position->first, current_expiry, expiry);
            } else if (current_expiry && (!keep_ttl || !is_alive(position->second))) {
                ttl_.cancel(current_expiry);
            }

            position->second.value = std::move(value);
            return true;
        }

        Entry new_entry{std::move(value), {}};
        std::string owned_key{key};
        if (!memory_tracker_.try_resize(released_bytes, entry_bytes(owned_key, new_entry))) {
            return false;
        }

        ttl_.replace(owned_key, new_entry.expires_at, expiry);
        store_.insert({std::move(owned_key), std::move(new_entry)});
        return true;
    }

    void erase_entry(typename EntryMap::iterator position, size_t accounted_bytes) {
        ttl_.cancel(position->second.expires_at);
        memory_tracker_.remove(MemoryUnit{accounted_bytes});
        store_.erase(position);
    }

    static size_t entry_bytes(const std::string& key, size_t value_bytes) noexcept {
        return key.capacity() + sizeof(Entry) + value_bytes;
    }

    static size_t entry_bytes(const std::string& key, const Entry& entry) noexcept {
        return entry_bytes(key, Bytes(entry.value));
    }

    static bool is_alive(const Entry& entry) noexcept {
        return !entry.expires_at || *entry.expires_at > ClockType::now();
    }

    static bool is_alive_at(const Entry& entry, time_point now) noexcept {
        return !entry.expires_at || *entry.expires_at > now;
    }

    typename EntryMap::const_iterator find_alive(std::string_view key) const {
        auto position = store_.find(key);
        if (position == store_.cend() || !is_alive(position->second)) {
            return store_.cend();
        }

        return position;
    }
};

} // namespace valstore::storage
