#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "database/storage/values/concepts.hpp"

namespace valstore::storage::types {

class ListType final {
public:
    ListType() = default;
    ListType(std::deque<std::string> deque) : data_(std::move(deque)) {
        for (const auto& value : data_) {
            member_bytes_ += value.size();
        }
    }

    template <StringRange Values>
    [[nodiscard]] bool can_append(Values&& values, size_t available) const {
        for (auto&& item : values) {
            const std::string_view value = item;
            if (available < sizeof(std::string) || value.size() > available - sizeof(std::string)) {
                return false;
            }

            available -= sizeof(std::string) + value.size();
        }

        return true;
    }

    size_t size() const noexcept {
        return data_.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return data_.empty();
    }

    template <typename T>
        requires std::constructible_from<std::string, T&&>
    size_t l_push(T&& value) {
        data_.emplace_front(std::forward<T>(value));
        member_bytes_ += data_.front().size();
        return data_.size();
    }

    template <typename T>
        requires std::constructible_from<std::string, T&&>
    size_t r_push(T&& value) {
        data_.emplace_back(std::forward<T>(value));
        member_bytes_ += data_.back().size();
        return data_.size();
    }

    std::optional<std::string> l_pop() {
        if (data_.empty()) {
            return std::nullopt;
        }

        member_bytes_ -= data_.front().size();
        std::string value = std::move(data_.front());
        data_.pop_front();

        return value;
    }

    template <StringResultElement Element = std::string>
    std::vector<Element> l_pop(size_t count) {
        std::vector<Element> result;
        count = std::min(count, data_.size());
        result.reserve(count);

        for (size_t index = 0; index < count; ++index) {
            member_bytes_ -= data_.front().size();
            result.emplace_back(std::move(data_.front()));
            data_.pop_front();
        }

        return result;
    }

    std::optional<std::string> r_pop() {
        if (data_.empty()) {
            return std::nullopt;
        }

        member_bytes_ -= data_.back().size();
        std::string value = std::move(data_.back());
        data_.pop_back();

        return value;
    }

    template <StringResultElement Element = std::string>
    std::vector<Element> r_pop(size_t count) {
        std::vector<Element> result;
        count = std::min(count, data_.size());
        result.reserve(count);

        for (size_t index = 0; index < count; ++index) {
            member_bytes_ -= data_.back().size();
            result.emplace_back(std::move(data_.back()));
            data_.pop_back();
        }

        return result;
    }

    [[nodiscard]] std::optional<size_t> item_size(int64_t index) const noexcept {
        const auto position = normalize_index(index);
        if (!position) return std::nullopt;

        return data_[*position].size();
    }

    [[nodiscard]] std::optional<std::string> index(int64_t index) const {
        const auto position = normalize_index(index);
        if (!position) return std::nullopt;

        return data_[*position];
    }

    bool set(int64_t index, std::string_view value) {
        const auto position = normalize_index(index);
        if (!position) return false;

        auto& item = data_[*position];
        const size_t old_size = item.size();
        item.assign(value);
        member_bytes_ = member_bytes_ - old_size + item.size();
        return true;
    }

    template <StringResultElement Element = std::string>
    std::vector<Element> range(int64_t start, int64_t stop) const {
        int64_t length = static_cast<int64_t>(data_.size());

        if (start < 0) start += length;
        if (stop < 0) stop += length;

        start = std::max(start, int64_t{0});
        stop = std::min(stop, length - 1);

        if (start > stop) return {};

        return {data_.begin() + start, data_.begin() + stop + 1};
    }

    std::optional<size_t> insert(bool before, std::string_view pivot, std::string_view value) {
        auto position = std::find(data_.begin(), data_.end(), pivot);
        if (position == data_.end()) {
            return std::nullopt;
        }

        if (!before) ++position;
        data_.emplace(position, value);
        member_bytes_ += value.size();

        return data_.size();
    }

    size_t member_bytes() const noexcept { return member_bytes_; }

    [[nodiscard]] bool contains(std::string_view value) const {
        return std::ranges::contains(data_, value);
    }

private:
    std::deque<std::string> data_;
    size_t member_bytes_ = 0;

    std::optional<size_t> normalize_index(int64_t index) const {
        int64_t length = static_cast<int64_t>(data_.size());

        if (index < 0) index += length;
        if (index < 0 || index >= length) {
            return std::nullopt;
        }

        return static_cast<size_t>(index);
    }
};

inline size_t GetBytes(const ListType& list) noexcept {
    return sizeof(ListType) + list.member_bytes() + list.size() * sizeof(std::string);
}

constexpr std::string_view GetTypeName(const ListType&) noexcept {
    return "list";
}

} // namespace valstore::storage::types
