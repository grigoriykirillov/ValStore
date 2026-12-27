#pragma once

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "hasher.hpp"

namespace valstore::hashmap {

namespace detail {

template <typename Hasher, typename Key>
concept ValidHasher = std::regular_invocable<const Hasher&, const Key&>
    && std::convertible_to<std::invoke_result_t<const Hasher&, const Key&>, std::size_t>;

template <typename Comparator, typename Key>
concept ValidComparator = std::predicate<const Comparator&, const Key&, const Key&>;

} // namespace detail

template <
    typename Key,
    typename Value,
    detail::ValidHasher<Key> HashFunc = Hash<Key>,
    detail::ValidComparator<Key> KeyComparator = std::equal_to<>
>
class HashMap final {
public:
    using key_type = Key;
    using mapped_type = Value;
    using value_type = std::pair<Key, Value>;
    using pointer = value_type*;
    using reference = value_type&;
    using const_reference = const value_type&;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = HashFunc;
    using key_equal = KeyComparator;

private:
    struct FlatNode {
        alignas(value_type) std::byte storage[sizeof(value_type)];

        template <typename Entry>
        void construct(Entry&& entry) {
            std::construct_at(reinterpret_cast<pointer>(storage), std::forward<Entry>(entry));
        }

        pointer get() noexcept {
            return std::launder(reinterpret_cast<pointer>(storage));
        }

        const value_type* get() const noexcept {
            return std::launder(reinterpret_cast<const value_type*>(storage));
        }
    };

    struct IndirectNode {
        pointer entry = nullptr;

        pointer get() noexcept { return entry; }
        const value_type* get() const noexcept { return entry; }
    };

    struct Probe {
        size_type index;
        size_type distance;

        bool found() const noexcept { return distance == 0; }
    };

    static constexpr size_type kFlatThreshold = 4 * sizeof(void*);
    static constexpr bool kIsFlat = sizeof(value_type) <= kFlatThreshold;

    using Node = std::conditional_t<kIsFlat, FlatNode, IndirectNode>;
    using PendingEntry = std::conditional_t<kIsFlat, value_type, pointer>;

    static constexpr size_type kMinCapacity = 16;
    static constexpr size_type kMaxCapacity = std::bit_floor(
        std::numeric_limits<difference_type>::max() / size_type{sizeof(Node)});
    static constexpr uint8_t kEmpty = 0;
    static constexpr uint8_t kSentinel = 1;
    static constexpr uint8_t kLongProbe = std::numeric_limits<uint8_t>::max();

    std::vector<Node> data_;
    std::vector<uint8_t> info_;
    size_type size_ = 0;
    [[no_unique_address]] HashFunc hash_;
    [[no_unique_address]] KeyComparator equal_;

    static constexpr size_type MaxEntries(size_type capacity) noexcept {
        return capacity * 4 / 5;
    }

    static size_type CapacityFor(size_type minimum) {
        if (minimum > kMaxCapacity) {
            throw std::length_error("HashMap capacity exceeds maximum");
        }

        return std::bit_ceil(std::max(kMinCapacity, minimum));
    }

    size_type slot_of(const Key& key) const {
        return hash_(key) & (capacity() - 1);
    }

    static uint8_t EncodeDistance(size_type distance) noexcept {
        return static_cast<uint8_t>(std::min<size_type>(distance, kLongProbe));
    }

    size_type distance_at(size_type index) const {
        if (info_[index] != kLongProbe) {
            return info_[index];
        }

        return ((index - slot_of(data_[index].get()->first)) & (capacity() - 1)) + 1;
    }

    void initialize_storage(size_type capacity) {
        data_.resize(capacity);
        info_.assign(capacity + 1, kEmpty);
        info_[capacity] = kSentinel;
    }

    void destroy_at(size_type index) noexcept {
        if constexpr (kIsFlat) {
            std::destroy_at(data_[index].get());
        } else {
            delete data_[index].entry;
            data_[index].entry = nullptr;
        }
    }

    void destroy_all() noexcept {
        if constexpr (std::is_trivially_destructible_v<value_type> && kIsFlat) {
            return;
        }

        const size_type slot_count = capacity();
        for (size_type i = 0; i < slot_count; ++i) {
            if (info_[i] != kEmpty) {
                destroy_at(i);
            }
        }
    }

    template <typename LookupKey>
    [[nodiscard]] Probe locate(const LookupKey& key, size_type hash) const {
        size_type index = hash & (capacity() - 1);
        for (size_type distance = 1; ; ++distance) {
            const size_type stored_distance = distance_at(index);
            if (stored_distance < distance) {
                return {index, distance};
            }

            if (stored_distance == distance && equal_(data_[index].get()->first, key)) {
                return {index, 0};
            }

            index = (index + 1) & (capacity() - 1);
        }
    }

    template <typename LookupKey>
    [[nodiscard]] size_type find_slot(const LookupKey& key) const {
        if (empty()) return capacity();

        const auto probe = locate(key, hash_(key));
        return probe.found() ? probe.index : capacity();
    }

    void place(PendingEntry entry, size_type index, size_type distance) {
        while (info_[index] != kEmpty) {
            const size_type stored_distance = distance_at(index);
            if (stored_distance < distance) {
                if constexpr (kIsFlat) {
                    std::swap(entry, *data_[index].get());
                } else {
                    std::swap(entry, data_[index].entry);
                }

                info_[index] = EncodeDistance(distance);
                distance = stored_distance;
            }

            index = (index + 1) & (capacity() - 1);
            ++distance;
        }

        if constexpr (kIsFlat) {
            data_[index].construct(std::move(entry));
        } else {
            data_[index].entry = entry;
        }

        info_[index] = EncodeDistance(distance);
        ++size_;
    }

    void rehash(size_type new_capacity) {
        std::vector<Node> previous_data(new_capacity);
        std::vector<uint8_t> previous_info(new_capacity + 1, kEmpty);
        previous_info.back() = kSentinel;

        data_.swap(previous_data);
        info_.swap(previous_info);
        size_ = 0;

        for (size_type index = 0; index < previous_data.size(); ++index) {
            if (previous_info[index] == kEmpty) continue;

            auto* entry = previous_data[index].get();
            const size_type home = slot_of(entry->first);

            if constexpr (kIsFlat) {
                place(std::move(*entry), home, 1);
                std::destroy_at(entry);
            } else {
                place(entry, home, 1);
            }
        }
    }

    template <typename MakeEntry>
    std::pair<size_type, bool> insert_if_absent(const Key& key, MakeEntry make_entry) {
        const size_type hash = hash_(key);
        Probe probe{hash & (capacity() - 1), 1};

        if (capacity() && info_[probe.index] != kEmpty) {
            probe = locate(key, hash);
            if (probe.found()) {
                return {probe.index, false};
            }
        }

        if (size_ >= MaxEntries(capacity())) [[unlikely]] {
            rehash(CapacityFor(capacity() * 2));
            probe = locate(key, hash);
        }

        if constexpr (kIsFlat) {
            place(make_entry(), probe.index, probe.distance);
        } else {
            place(new value_type(make_entry()), probe.index, probe.distance);
        }

        return {probe.index, true};
    }

    [[nodiscard]] size_type find_string_slot(std::string_view key) const
        requires std::same_as<Key, std::string>
    {
        if constexpr (detail::ValidHasher<HashFunc, std::string_view> &&
                      std::predicate<const KeyComparator&, const Key&, std::string_view>) {
            return find_slot(key);
        } else {
            return find_slot(std::string{key});
        }
    }

    void erase_at(size_type index) {
        --size_;
        destroy_at(index);
        info_[index] = kEmpty;

        while (true) {
            size_type next = (index + 1) & (capacity() - 1);
            const size_type distance = distance_at(next);
            if (distance <= 1) {
                break;
            }

            if constexpr (kIsFlat) {
                data_[index].construct(std::move(*data_[next].get()));
                std::destroy_at(data_[next].get());
            } else {
                data_[index].entry = data_[next].entry;
                data_[next].entry = nullptr;
            }

            info_[index] = EncodeDistance(distance - 1);
            info_[next] = kEmpty;
            index = next;
        }
    }

public:
    template <bool IsConst>
    class BaseIterator {
    private:
        friend class HashMap;

        using NodePointer = std::conditional_t<IsConst, const Node*, Node*>;

        const uint8_t* info_ = nullptr;
        NodePointer node_ = nullptr;

        BaseIterator(const uint8_t* info, NodePointer node)
            : info_(info)
            , node_(node)
        {
            skip_empty_slots();
        }

        void skip_empty_slots() noexcept {
            while (info_ && *info_ == kEmpty) {
                ++info_;
                ++node_;
            }
        }

    public:
        using iterator_category = std::forward_iterator_tag;
        using iterator_concept = std::forward_iterator_tag;
        using value_type = std::pair<Key, Value>;
        using difference_type = std::ptrdiff_t;
        using pointer = std::conditional_t<IsConst, const value_type*, value_type*>;
        using reference = std::conditional_t<IsConst, const value_type&, value_type&>;

        BaseIterator() = default;

        reference operator*() const noexcept { return *node_->get(); }
        pointer operator->() const noexcept { return node_->get(); }

        BaseIterator& operator++() noexcept {
            ++info_;
            ++node_;
            skip_empty_slots();
            return *this;
        }

        BaseIterator operator++(int) noexcept {
            auto previous = *this;
            ++*this;
            return previous;
        }

        bool operator==(const BaseIterator& other) const noexcept {
            return info_ == other.info_;
        }

        operator BaseIterator<true>() const noexcept
        requires (!IsConst) {
            return BaseIterator<true>(info_, node_);
        }
    };

    using iterator = BaseIterator<false>;
    using const_iterator = BaseIterator<true>;

    HashMap() : HashMap(kMinCapacity) {}

    explicit HashMap(size_type initial_capacity, HashFunc hash = {}, KeyComparator comparator = {})
        : hash_(std::move(hash))
        , equal_(std::move(comparator))
    {
        initialize_storage(CapacityFor(initial_capacity));
    }

    HashMap(std::initializer_list<value_type> init, HashFunc hash = {}, KeyComparator comparator = {})
        : HashMap(init.size() * 2, std::move(hash), std::move(comparator))
    {
        for (const auto& entry : init) {
            insert(entry);
        }
    }

    template <std::input_iterator It>
    HashMap(It first, It last, HashFunc hash = {}, KeyComparator comparator = {})
        : HashMap(kMinCapacity, std::move(hash), std::move(comparator))
    {
        for (; first != last; ++first) {
            insert(*first);
        }
    }

    HashMap(const HashMap& other)
        : hash_(other.hash_)
        , equal_(other.equal_)
    {
        const size_type slot_count = other.capacity();
        initialize_storage(slot_count);

        for (size_type i = 0; i < slot_count; ++i) {
            if (other.info_[i] == kEmpty) continue;

            if constexpr (kIsFlat) {
                data_[i].construct(*other.data_[i].get());
            } else {
                data_[i].entry = new value_type(*other.data_[i].entry);
            }

            info_[i] = other.info_[i];
            ++size_;
        }
    }

    HashMap(HashMap&& other) noexcept
        : data_(std::move(other.data_))
        , info_(std::move(other.info_))
        , size_(std::exchange(other.size_, 0))
        , hash_(std::move(other.hash_))
        , equal_(std::move(other.equal_))
    {}

    HashMap& operator=(const HashMap& other) & {
        if (this != &other) {
            HashMap previous(other);
            swap(previous);
        }

        return *this;
    }

    HashMap& operator=(HashMap&& other) & noexcept {
        if (this != &other) {
            destroy_all();
            data_ = std::move(other.data_);
            info_ = std::move(other.info_);
            size_ = std::exchange(other.size_, 0);
            hash_ = std::move(other.hash_);
            equal_ = std::move(other.equal_);
        }

        return *this;
    }

    ~HashMap() {
        destroy_all();
    }

    iterator begin() noexcept { return {info_.data(), data_.data()}; }

    iterator end() noexcept {
        const size_type slot_count = capacity();
        return {info_.data() + slot_count, data_.data() + slot_count};
    }

    const_iterator begin() const noexcept { return {info_.data(), data_.data()}; }

    const_iterator end() const noexcept {
        const size_type slot_count = capacity();
        return {info_.data() + slot_count, data_.data() + slot_count};
    }

    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator cend() const noexcept { return end(); }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    size_type size() const noexcept { return size_; }
    size_type capacity() const noexcept { return data_.size(); }

    double load_factor() const noexcept {
        if (empty()) return 0.0;
        return static_cast<double>(size_) / static_cast<double>(capacity());
    }

    [[nodiscard]] size_type capacity_for_size(size_type count) const {
        if (count <= MaxEntries(capacity())) return capacity();
        if (count > MaxEntries(kMaxCapacity)) {
            throw std::length_error("HashMap reserve exceeds maximum");
        }

        return CapacityFor(count + (count + 3) / 4);
    }

    void reserve(size_type count) {
        const auto required = capacity_for_size(count);
        if (required > capacity()) {
            rehash(required);
        }
    }

    template <typename Self>
    auto find(this Self& self, const Key& key) {
        using Iter = std::conditional_t<std::is_const_v<Self>, const_iterator, iterator>;
        const size_type slot_count = self.capacity();
        size_type index = self.find_slot(key);
        if (index == slot_count) {
            return Iter(self.info_.data() + slot_count, self.data_.data() + slot_count);
        }

        return Iter(self.info_.data() + index, self.data_.data() + index);
    }

    template <typename Self, typename K>
    auto find(this Self& self, K key)
        requires std::same_as<Key, std::string>
            && std::convertible_to<K, std::string_view>
            && (!std::same_as<std::remove_cvref_t<K>, std::string>)
    {
        using Iter = std::conditional_t<std::is_const_v<Self>, const_iterator, iterator>;
        const size_type slot_count = self.capacity();
        size_type index = self.find_string_slot(std::string_view{key});
        if (index == slot_count) {
            return Iter(self.info_.data() + slot_count, self.data_.data() + slot_count);
        }

        return Iter(self.info_.data() + index, self.data_.data() + index);
    }

    template <typename Self>
    auto& at(this Self& self, const Key& key) {
        size_type index = self.find_slot(key);
        if (index == self.capacity()) {
            throw std::out_of_range("HashMap::at: key not found");
        }

        return self.data_[index].get()->second;
    }

    [[nodiscard]] bool contains(const Key& key) const {
        return find_slot(key) != capacity();
    }

    template <typename K>
    [[nodiscard]] bool contains(K key) const
        requires std::same_as<Key, std::string>
            && std::convertible_to<K, std::string_view>
            && (!std::same_as<std::remove_cvref_t<K>, std::string>)
    {
        return find_string_slot(std::string_view{key}) != capacity();
    }

    [[nodiscard]] size_type count(const Key& key) const {
        return contains(key) ? 1 : 0;
    }

    Value& operator[](Key key)
    requires std::default_initializable<Value>
    {
        const auto result = insert_if_absent(key, [&] {
            return value_type{std::move(key), Value{}};
        });

        return data_[result.first].get()->second;
    }

    std::pair<iterator, bool> insert(const value_type& entry) {
        const auto [index, inserted] = insert_if_absent(entry.first, [&] { return entry; });
        return {{info_.data() + index, data_.data() + index}, inserted};
    }

    std::pair<iterator, bool> insert(value_type&& entry) {
        const auto [index, inserted] = insert_if_absent(entry.first, [&] { return std::move(entry); });
        return {{info_.data() + index, data_.data() + index}, inserted};
    }

    template <typename... Args>
        requires std::constructible_from<value_type, Args...>
    std::pair<iterator, bool> emplace(Args&&... args) {
        return insert(value_type(std::forward<Args>(args)...));
    }

    bool erase(const Key& key) {
        size_type index = find_slot(key);
        if (index == capacity()) {
            return false;
        }
        erase_at(index);
        return true;
    }

    template <typename K>
    bool erase(K key)
        requires std::same_as<Key, std::string>
            && std::convertible_to<K, std::string_view>
            && (!std::same_as<std::remove_cvref_t<K>, std::string>)
    {
        size_type index = find_string_slot(std::string_view{key});
        if (index == capacity()) {
            return false;
        }
        erase_at(index);
        return true;
    }

    iterator erase(iterator position) {
        size_type index = static_cast<size_type>(position.info_ - info_.data());
        erase_at(index);
        return {info_.data() + index, data_.data() + index};
    }

    void clear() noexcept {
        destroy_all();
        const size_type slot_count = capacity();
        std::fill(info_.begin(), info_.begin() + static_cast<difference_type>(slot_count), kEmpty);
        size_ = 0;
    }

    void swap(HashMap& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(info_, other.info_);
        std::swap(size_, other.size_);
        std::swap(hash_, other.hash_);
        std::swap(equal_, other.equal_);
    }

    hasher hash_function() const { return hash_; }
    key_equal key_eq() const { return equal_; }
};

template <typename Key, typename Value, typename HashFunc, typename KeyComparator>
void swap(HashMap<Key, Value, HashFunc, KeyComparator>& a, HashMap<Key, Value, HashFunc, KeyComparator>& b) noexcept {
    a.swap(b);
}

} // namespace valstore::hashmap
