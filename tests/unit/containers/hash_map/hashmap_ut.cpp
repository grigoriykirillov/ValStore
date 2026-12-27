#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <random>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "containers/hash_map/hashmap.hpp"

namespace {

using valstore::hashmap::Hash;
using valstore::hashmap::HashMap;
namespace detail = valstore::hashmap::detail;

TEST(HashMap, DuplicateInsertionKeepsOriginalValueAndIterator) {
    HashMap<int, std::string> map;
    auto [original, inserted] = map.insert({1, "original"});
    ASSERT_TRUE(inserted);

    const auto [existing, replaced] = map.emplace(1, "replacement");
    EXPECT_FALSE(replaced);
    EXPECT_EQ(existing, original);
    EXPECT_EQ(map.at(1), "original");
    EXPECT_EQ(map.size(), 1u);

    map.reserve(128);
    EXPECT_EQ(map.at(1), "original");
    EXPECT_TRUE(map.erase(1));
}

TEST(HashMap, LookupDoesNotCreateMissingKeys) {
    HashMap<int, int> map;
    EXPECT_DOUBLE_EQ(map.load_factor(), 0.0);
    EXPECT_EQ(map.find(1), map.end());
    EXPECT_THROW(map.at(1), std::out_of_range);
    EXPECT_FALSE(map.erase(1));

    map[1] = 10;
    map[1] = 20;
    EXPECT_DOUBLE_EQ(map.load_factor(), 1.0 / map.capacity());
    const auto& view = std::as_const(map);
    EXPECT_EQ(view.count(1), 1u);
    EXPECT_EQ(view.at(1), 20);
    EXPECT_EQ(view.count(2), 0u);
    EXPECT_THROW(view.at(2), std::out_of_range);
    EXPECT_EQ(view.size(), 1u);
}

TEST(HashMap, CopyRemainsIndependentAfterAssignmentAndClear) {
    using Payload = std::array<int, 32>;
    HashMap<int, Payload> original{{1, Payload{10}}, {2, Payload{20}}};
    auto copy = original;
    copy.at(1).front() = 30;
    EXPECT_EQ(original.at(1).front(), 10);

    original = copy;
    copy.clear();
    EXPECT_EQ(copy.begin(), copy.end());
    EXPECT_EQ(original.at(1).front(), 30);
    EXPECT_EQ(original.at(2).front(), 20);
    EXPECT_TRUE(copy.emplace(1, Payload{40}).second);
}

template <size_t Padding>
struct ThrowingValue {
    std::shared_ptr<int> resource;
    bool fail_on_copy = false;
    std::array<std::byte, Padding> padding{};

    explicit ThrowingValue(std::shared_ptr<int> value) : resource(std::move(value)) {}

    ThrowingValue(const ThrowingValue& other) : resource(other.resource) {
        if (other.fail_on_copy) throw std::runtime_error{"Copy failed"};
    }

    ThrowingValue(ThrowingValue&&) noexcept = default;
    ThrowingValue& operator=(ThrowingValue&&) noexcept = default;
};

template <size_t Padding>
void CheckFailedCopy() {
    using Map = HashMap<int, ThrowingValue<Padding>>;

    auto resource = std::make_shared<int>(42);
    Map source;
    source.emplace(1, resource);
    source.emplace(2, resource);
    std::next(source.begin())->second.fail_on_copy = true;

    const auto owners = resource.use_count();
    EXPECT_THROW(static_cast<void>(Map{source}), std::runtime_error);
    EXPECT_EQ(resource.use_count(), owners);
}

TEST(HashMap, FailedCopyReleasesPreviouslyConstructedEntries) {
    CheckFailedCopy<0>();
    CheckFailedCopy<64>();
}

TEST(HashMap, MovingAndGrowingPreservesOwnedValues) {
    HashMap<int, std::unique_ptr<int>> source;
    auto value = std::make_unique<int>(99);
    const auto* address = value.get();
    ASSERT_TRUE(source.insert({1, std::move(value)}).second);
    EXPECT_FALSE(source.emplace(1, std::make_unique<int>(0)).second);

    auto moved = std::move(source);
    EXPECT_TRUE(source.empty());
    EXPECT_EQ(source.begin(), source.end());
    EXPECT_FALSE(source.contains(1));
    source.emplace(1, std::make_unique<int>(0));
    EXPECT_EQ(*source.at(1), 0);
    moved.reserve(5000);
    for (int key = 2; key <= 5000; ++key) {
        moved.emplace(key, std::make_unique<int>(key));
    }

    source = std::move(moved);
    EXPECT_TRUE(moved.empty());
    EXPECT_EQ(source.at(1).get(), address);
    EXPECT_EQ(*source.at(5000), 5000);
    EXPECT_TRUE(source.erase(1));
    EXPECT_FALSE(source.contains(1));
}

TEST(HashMap, SwapTransfersBothSetsOfEntries) {
    HashMap<int, int> first{{1, 10}};
    HashMap<int, int> second{{2, 20}, {3, 30}};
    first.swap(second);
    EXPECT_EQ(first.size(), 2u);
    EXPECT_EQ(second.at(1), 10);

    std::swap(first, second);
    EXPECT_EQ(first.at(1), 10);
    EXPECT_EQ(second.at(3), 30);
}

TEST(HashMapIteratorTest, ConstViewTraversesTheSameEntries) {
    HashMap<int, int> map{{1, 10}, {2, 20}};
    HashMap<int, int>::const_iterator first = map.begin();
    const auto& view = std::as_const(map);
    EXPECT_EQ(first, view.cbegin());
    EXPECT_EQ(std::distance(first, view.cend()), 2);
}

TEST(HashMapIteratorTest, RangeAlgorithmsVisitEachEntryAndCanUpdateValues) {
    HashMap<int, int> map{{1, 10}, {2, 20}, {3, 30}};
    std::ranges::for_each(map, [](auto& entry) { entry.second += entry.first; });

    const auto& view = map;
    std::vector<std::pair<int, int>> entries;
    std::ranges::copy(view, std::back_inserter(entries));
    std::ranges::sort(entries);
    EXPECT_EQ(entries, (std::vector<std::pair<int, int>>{{1, 11}, {2, 22}, {3, 33}}));
}

TEST(HashMapIteratorTest, ConstructFromFilteredRange) {
    HashMap<int, int> src;
    for (int i = 0; i < 20; ++i) src.insert({i, i});
    std::vector<std::pair<int, int>> evens;
    std::copy_if(src.begin(), src.end(), std::back_inserter(evens),
                 [](const auto& kv) { return kv.first % 2 == 0; });
    HashMap<int, int> dst(evens.begin(), evens.end());
    EXPECT_EQ(dst.size(), 10u);
    for (int i = 0; i < 20; i += 2) EXPECT_TRUE(dst.contains(i));
    for (int i = 1; i < 20; i += 2) EXPECT_FALSE(dst.contains(i));
}

TEST(HashTest, TableUsesConsistentHashesForOwnedAndBorrowedStrings) {
    HashMap<std::string, int> map;
    const auto hash = map.hash_function();
    const auto equal = map.key_eq();
    for (const std::string key : {"", "hello", "longer than a short string"}) {
        EXPECT_EQ(hash(key), Hash<std::string_view>{}(key));
        EXPECT_TRUE(equal(key, std::string_view{key}));
    }
    EXPECT_FALSE(equal("foo", "bar"));
}

TEST(HashTest, GenericFallbackAgreesForEqualFloatingPointKeys) {
    HashMap<double, int> map;
    map.emplace(0.0, 1);
    EXPECT_EQ(map.at(-0.0), 1);
    EXPECT_FALSE(map.emplace(-0.0, 2).second);
}

TEST(HashMapLookup, StringViewUsesConfiguredHashAndEqualityAfterGrowth) {
    struct LengthHash {
        size_t operator()(const std::string& key) const noexcept { return key.size(); }
    };
    struct SameLength {
        bool operator()(const std::string& left, const std::string& right) const noexcept {
            return left.size() == right.size();
        }
    };

    HashMap<std::string, size_t, LengthHash, SameLength> map;
    for (size_t length = 1; length <= 128; ++length) {
        map.emplace(std::string(length, 'a'), length);
    }
    const std::string other(73, 'b');
    const std::string_view key{other};
    ASSERT_TRUE(map.contains(key));
    auto position = map.find(key);
    ASSERT_NE(position, map.end());
    EXPECT_EQ(position->second, key.size());
    EXPECT_TRUE(map.erase(key));
    EXPECT_EQ(map.find(key), map.end());
    EXPECT_FALSE(map.contains(std::string(73, 'a')));
}

TEST(HashMapLookup, MixedOperationsMatchStandardMap) {
    std::mt19937 random{42};
    HashMap<std::string, unsigned> actual;
    std::unordered_map<std::string, unsigned> expected;

    for (size_t step = 0; step < 20000; ++step) {
        const auto key = std::string(80, 'a') + std::to_string(random() % 1024);
        const std::string_view view{key};

        switch (random() % 4) {
            case 0:
                EXPECT_EQ(actual.erase(view), expected.erase(key) != 0);
                break;
            case 1:
                EXPECT_EQ(actual.contains(view), expected.contains(key));
                break;
            case 2:
                EXPECT_EQ(actual.emplace(key, 1u).second, expected.emplace(key, 1u).second);
                break;
            default:
                actual[key] = expected[key] = random();
                break;
        }

        ASSERT_EQ(actual.size(), expected.size());
    }

    for (const auto& [key, value] : expected) {
        const auto position = actual.find(std::string_view{key});
        ASSERT_NE(position, actual.end());
        EXPECT_EQ(position->second, value);
    }
}

TEST(HashMapInsertion, ExistingKeyAtLoadLimitKeepsCapacityAndReferences) {
    HashMap<int, int> map(16);
    for (int key = 0; key < 12; ++key) {
        map.emplace(key, key);
    }

    auto* value = &map.at(7);
    EXPECT_FALSE(map.emplace(7, 42).second);
    EXPECT_EQ(map.capacity(), 16u);
    EXPECT_EQ(&map[7], value);
    EXPECT_EQ(map.at(7), 7);

    map.emplace(12, 12);
    EXPECT_EQ(map.capacity(), 32u);
    EXPECT_EQ(map.at(7), 7);
}

TEST(HashMapInsertion, HashesNewKeyOnceWithoutGrowth) {
    struct CountingHash {
        size_t* calls;

        size_t operator()(int key) const noexcept {
            ++*calls;
            return static_cast<size_t>(key);
        }
    };

    size_t calls = 0;
    HashMap<int, int, CountingHash> map(16, CountingHash{&calls});
    map.emplace(1, 100);
    map[2] = 200;

    const auto [position, inserted] = map.emplace(17, 300);
    ASSERT_TRUE(inserted);
    EXPECT_EQ(calls, 3u);
    EXPECT_EQ(position->first, 17);
    EXPECT_EQ(position->second, 300);
    EXPECT_EQ(map.at(2), 200);
}

TEST(HashMapCapacity, ReserveOnlyGrowsWhenRequired) {
    using Table = HashMap<int, int>;
    constexpr auto maximum = std::numeric_limits<size_t>::max();

    Table map;
    map.emplace(1, 42);
    map.reserve(128);
    const auto capacity = map.capacity();
    const auto* value = &map.at(1);

    map.reserve(64);
    EXPECT_EQ(map.capacity(), capacity);
    EXPECT_EQ(&map.at(1), value);

    EXPECT_THROW(map.reserve(maximum), std::length_error);
    EXPECT_THROW(static_cast<void>(Table(maximum)), std::length_error);
    EXPECT_EQ(map.at(1), 42);
    EXPECT_EQ(map.capacity(), capacity);
}

TEST(HashMapCollision, WrappedClusterMaintainsDistancesAcrossByteBoundary) {
    struct LastSlot {
        size_t operator()(int) const noexcept {
            return std::numeric_limits<size_t>::max();
        }
    };

    HashMap<int, int, LastSlot> table;
    for (int key = 0; key < 300; ++key) {
        const auto [position, inserted] = table.emplace(key, key + 1);
        ASSERT_TRUE(inserted);
        ASSERT_EQ(position->first, key);
    }

    for (int key : {0, 254, 255, 256, 299}) {
        ASSERT_TRUE(table.erase(key));
        EXPECT_FALSE(table.contains(key));
        EXPECT_TRUE(table.emplace(key, key + 1).second);
    }

    table.reserve(2000);
    for (int key = 0; key < 300; ++key) {
        EXPECT_EQ(table.at(key), key + 1);
    }

    for (int key = 0; key < 150; ++key) {
        ASSERT_TRUE(table.erase(key));
    }
    ASSERT_EQ(table.size(), 150u);
    for (auto position = table.begin(); position != table.end();) {
        EXPECT_GE(position->first, 150);
        position = table.erase(position);
    }
    EXPECT_TRUE(table.empty());
}

TEST(HashMapCollision, MixedOperationsMatchStandardMapAcrossResizes) {
    struct Clustered {
        size_t operator()(int key) const noexcept {
            return static_cast<size_t>(key % 16 - 8);
        }
    };

    HashMap<int, int, Clustered> table;
    std::unordered_map<int, int> reference;
    std::mt19937 random{42};

    for (int step = 0; step < 10000; ++step) {
        const int key = random() % 600;
        switch (random() % 4) {
            case 0:
                EXPECT_EQ(table.erase(key), reference.erase(key) != 0);
                break;
            case 1:
                table[key] = step;
                reference[key] = step;
                break;
            case 2: {
                const auto [position, inserted] = table.emplace(key, step);
                EXPECT_EQ(inserted, reference.emplace(key, step).second);
                EXPECT_EQ(position->first, key);
                EXPECT_EQ(position->second, reference.at(key));
                break;
            }
            default:
                EXPECT_EQ(table.contains(key), reference.contains(key));
                break;
        }

        ASSERT_EQ(table.size(), reference.size());
        if (step % 100 == 0) {
            for (const auto& [stored_key, value] : reference) {
                ASSERT_EQ(table.at(stored_key), value);
            }
        }
    }
}

#ifdef __SIZEOF_INT128__
TEST(HashPolicyTest, PortableMixMatchesNativeProduct) {
    constexpr std::array<uint64_t, 7> boundaries{
        0, 1, 0xffffffff, 0x100000000, 0x100000001, 0x8000000000000000, 0xffffffffffffffff
    };

    for (const auto left : boundaries) {
        for (const auto right : boundaries) {
            EXPECT_EQ(detail::PortableWyMix(left, right), detail::WyMix(left, right));
        }
    }

    std::mt19937_64 generator{42};
    for (size_t index = 0; index < 4096; ++index) {
        const auto left = generator();
        const auto right = generator();
        EXPECT_EQ(detail::PortableWyMix(left, right), detail::WyMix(left, right));
    }
}
#endif

TEST(HashPolicyTest, StringHashesStayStableAcrossArithmeticBackends) {
    constexpr std::pair<size_t, uint64_t> examples[] = {
        {0, 0x1ff5c2923a788d2cULL},
        {1, 0x4dcaf4079358963bULL},
        {3, 0x1993b7670773625eULL},
        {4, 0xd5e82afa8e6a7f99ULL},
        {7, 0x54a7a1e925a39d5cULL},
        {8, 0xa4a95a185f64f310ULL},
        {9, 0x4c26ff2938660bf4ULL},
        {16, 0x4e1cfd82392df446ULL},
        {17, 0x429a1b4a5764ed09ULL},
        {32, 0x612068aeca08993dULL},
        {97, 0x07e854078401cd46ULL},
    };

    for (const auto& [length, expected] : examples) {
        std::string key;
        for (size_t index = 0; index < length; ++index) {
            key += static_cast<char>(index * 71 + 32);
        }

        EXPECT_EQ(Hash<std::string>{}(key), static_cast<size_t>(expected)) << length;
        EXPECT_EQ(Hash<std::string_view>{}(key), static_cast<size_t>(expected)) << length;
    }
}

} // namespace
