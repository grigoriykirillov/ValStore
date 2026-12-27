#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "containers/hash_map/hashmap.hpp"
#include "database/storage/values/concepts.hpp"

namespace valstore::storage::types {

class SetType final {
    using storage_type = valstore::hashmap::HashMap<std::string, std::monostate>;

    static constexpr size_t kSlotBytes = sizeof(std::string) + sizeof(std::monostate);

public:
    static constexpr size_t member_cost(std::string_view member) noexcept {
        return member.size() + sizeof(std::monostate);
    }

    template <StringRange Members>
    [[nodiscard]] bool can_append(Members&& members, size_t available) const {
        size_t count = 0;
        size_t remaining = available;
        for (auto&& member : members) {
            if (member_cost(member) > remaining) {
                return distinct_members_fit(members, available);
            }

            remaining -= member_cost(member);
            ++count;
        }

        return slots_fit(count, remaining) || distinct_members_fit(members, available);
    }

    size_t size() const noexcept {
        return data_.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return data_.empty();
    }

    bool add(std::string member) {
        auto [position, inserted] = data_.insert(storage_type::value_type{std::move(member), {}});
        if (inserted) {
            member_bytes_ += position->first.size();
        }

        return inserted;
    }

    bool remove(std::string_view member) {
        auto position = data_.find(member);
        if (position == data_.end()) {
            return false;
        }

        member_bytes_ -= position->first.size();
        data_.erase(position);
        return true;
    }

    bool is_member(std::string_view member) const {
        return data_.contains(member);
    }

    std::vector<std::string> members() const {
        std::vector<std::string> result;
        result.reserve(data_.size());

        for (const auto& [key, _] : data_) {
            result.push_back(key);
        }

        return result;
    }

    template <std::same_as<SetType>... Sets>
    static SetType unite(const Sets&... sets) {
        SetType result;
        (std::invoke(
            [&](const SetType& source) {
                for (const auto& [key, _] : source.data_) {
                    result.add(key);
                }
            }, sets), ...);

        return result;
    }

    template <typename Visitor>
    static void visit_intersection(std::span<const SetType* const> sets, Visitor visit) {
        if (sets.empty() || std::ranges::contains(sets, nullptr)) {
            return;
        }

        const auto* smallest = std::ranges::min(sets, {}, &SetType::size);
        for (const auto& [member, _] : smallest->data_) {
            if (std::ranges::all_of(sets, [&](const SetType* set) {
                return set == smallest || set->is_member(member);
            })) {
                visit(member);
            }
        }
    }

    template <std::same_as<SetType> First, std::same_as<SetType>... Rest>
    static SetType inter(const First& first, const Rest&... rest) {
        SetType result;
        visit_intersection(std::array{&first, &rest...}, [&](const auto& member) {
            result.add(member);
        });

        return result;
    }

    template <std::same_as<SetType> First, std::same_as<SetType>... Rest>
    static SetType diff(const First& first, const Rest&... rest) {
        SetType result;
        for (const auto& [key, _] : first.data_) {
            if (!(rest.data_.contains(key) || ...)) {
                result.add(key);
            }
        }

        return result;
    }

    static bool move(SetType& source, SetType& destination, std::string_view member) {
        auto position = source.data_.find(member);
        if (position == source.data_.end()) {
            return false;
        }
        if (&source == &destination) {
            return true;
        }

        destination.add(position->first);
        source.member_bytes_ -= position->first.size();
        source.data_.erase(position);
        return true;
    }

    size_t member_bytes() const noexcept { return member_bytes_; }

    [[nodiscard]] auto member_names() const & {
        return std::views::keys(data_);
    }

    auto member_names() const && = delete;

    friend size_t GetBytes(const SetType& set) noexcept;

private:
    storage_type data_;
    size_t member_bytes_ = 0;

    bool slots_fit(size_t additional, size_t available) const {
        const size_t capacity = data_.capacity_for_size(size() + additional);
        return capacity - data_.capacity() <= available / kSlotBytes;
    }

    template <StringRange Members>
    bool distinct_members_fit(Members&& members, size_t available) const {
        if constexpr (std::ranges::sized_range<Members>) {
            if (std::ranges::size(members) == 1) return is_member(*std::ranges::begin(members));
        }

        using Reference = std::ranges::range_reference_t<Members>;
        constexpr bool borrowed = std::is_lvalue_reference_v<Reference> ||
            std::same_as<std::remove_cvref_t<Reference>, std::string_view>;
        using PendingKey = std::conditional_t<borrowed, std::string_view, std::string>;

        hashmap::HashMap<PendingKey, std::monostate> pending;
        for (auto&& item : members) {
            const std::string_view member = item;
            if (is_member(member) || !pending.emplace(member, std::monostate{}).second) {
                continue;
            }

            if (member_cost(member) > available) {
                return false;
            }
            available -= member_cost(member);
        }

        return slots_fit(pending.size(), available);
    }
};

inline size_t GetBytes(const SetType& set) noexcept {
    return sizeof(SetType) + set.member_bytes() + set.size() * sizeof(std::monostate)
        + set.data_.capacity() * SetType::kSlotBytes;
}

constexpr std::string_view GetTypeName(const SetType&) noexcept {
    return "set";
}

} // namespace valstore::storage::types
