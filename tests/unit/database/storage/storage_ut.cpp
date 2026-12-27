#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <expected>
#include <ranges>
#include <string>

#include "database/storage/storage.hpp"
#include "unit/support/fake_clock.hpp"

namespace {

using FakeClock = valstore::storage::detail::FakeClock;
using TestStorage = valstore::storage::Storage<FakeClock>;
using valstore::storage::MemoryUnit;
using valstore::storage::StorageValue;
using valstore::storage::types::ListType;
using valstore::storage::types::SetType;
using valstore::storage::types::StringType;
using valstore::storage::operator""_b;
using ms = std::chrono::milliseconds;

static StorageValue StringValue(std::string value) {
    return StorageValue{StringType{std::move(value)}};
}

class StorageTest : public testing::Test {
protected:
    TestStorage storage;
    void SetUp() override { FakeClock::reset(); }
};

TEST_F(StorageTest, OverwriteReplacesValueWithoutAddingAKey) {
    EXPECT_TRUE(storage.keys().empty());
    ASSERT_TRUE(storage.set("key", StringValue("first")));
    ASSERT_TRUE(storage.set("other", StringValue("value")));
    const auto usage = storage.memory_usage();

    ASSERT_TRUE(storage.set("key", StringValue("final")));
    const auto value = storage.get("key");
    ASSERT_TRUE(value);
    EXPECT_EQ(std::get<StringType>(*value).data, "final");
    EXPECT_EQ(storage.size(), 2u);
    EXPECT_EQ(storage.memory_usage(), usage);
    EXPECT_THAT(storage.keys(), testing::UnorderedElementsAre("key", "other"));
}

TEST_F(StorageTest, EraseRemovesOnlyExistingKeys) {
    ASSERT_TRUE(storage.set("key", StringValue("value")));
    ASSERT_TRUE(storage.erase("key"));
    EXPECT_FALSE(storage.exists("key"));
    EXPECT_FALSE(storage.get("key"));
    EXPECT_FALSE(storage.type("key"));
    EXPECT_FALSE(storage.erase("key"));
    EXPECT_FALSE(storage.expire("key", ms{100}));
    EXPECT_EQ(storage.size(), 0u);
}

TEST_F(StorageTest, ExpiredKeyRemainsAllocatedUntilActiveExpiry) {
    ASSERT_TRUE(storage.set("key", StringValue("value"), ms{100}));
    const auto usage = storage.memory_usage();
    FakeClock::advance(ms{100});
    EXPECT_FALSE(storage.get("key"));
    EXPECT_EQ(storage.size(), 1u);
    EXPECT_EQ(storage.memory_usage(), usage);

    storage.active_expire_cycle();
    EXPECT_EQ(storage.size(), 0u);
    EXPECT_EQ(storage.memory_usage(), 0_b);
}

TEST_F(StorageTest, BatchRemovalCancelsOnlyDeletedDeadlines) {
    ASSERT_TRUE(storage.set("removed", StringValue("first"), ms{100}));
    ASSERT_TRUE(storage.set("kept", StringValue("second"), ms{200}));

    TestStorage::WriteBatch changes;
    changes["removed"] = std::nullopt;
    changes["absent"] = std::nullopt;
    changes["kept"] = StringValue("replacement");
    ASSERT_TRUE(storage.apply(std::move(changes), true));

    EXPECT_FALSE(storage.take("removed"));
    EXPECT_EQ(storage.size(), 1u);
    EXPECT_EQ(storage.memory_usage("kept"), storage.memory_usage());
    EXPECT_EQ(storage.time_until_next_expiry(), ms{200});

    FakeClock::advance(ms{200});
    EXPECT_FALSE(storage.take("kept"));
    storage.active_expire_cycle();
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
}

TEST_F(StorageTest, ReadsAgreeAboutVisibilityAtTheDeadline) {
    ASSERT_TRUE(storage.set("key", StringValue("value"), ms{100}));
    FakeClock::advance(ms{99});
    EXPECT_TRUE(storage.get("key"));
    EXPECT_TRUE(storage.exists("key"));
    EXPECT_EQ(storage.type("key"), "string");
    EXPECT_TRUE(storage.memory_usage("key"));
    EXPECT_THAT(storage.keys(), testing::ElementsAre("key"));

    FakeClock::advance(ms{1});
    EXPECT_FALSE(storage.get("key"));
    EXPECT_FALSE(storage.exists("key"));
    EXPECT_FALSE(storage.type("key"));
    EXPECT_FALSE(storage.memory_usage("key"));
    EXPECT_TRUE(storage.keys().empty());
}

TEST_F(StorageTest, ReschedulingReplacesBothEarlierAndLaterDeadlines) {
    ASSERT_TRUE(storage.set("key", StringValue("value")));
    EXPECT_FALSE(storage.remaining_ttl("key"));
    ASSERT_TRUE(storage.expire("key", ms{100}));
    ASSERT_TRUE(storage.expire("key", ms{1000}));
    FakeClock::advance(ms{300});
    EXPECT_EQ(storage.remaining_ttl("key"), ms{700});

    ASSERT_TRUE(storage.expire("key", ms{50}));
    EXPECT_EQ(storage.remaining_ttl("key"), ms{50});
    FakeClock::advance(ms{50});
    EXPECT_FALSE(storage.remaining_ttl("key"));
    EXPECT_FALSE(storage.get("key"));
}

TEST_F(StorageTest, EraseExpiredKeyDirectly) {
    storage.set("k", StringValue("v"), ms{100});
    FakeClock::advance(ms{100});
    EXPECT_TRUE(storage.erase("k"));
    EXPECT_EQ(storage.size(), 0u);
}

TEST_F(StorageTest, RejectedUpdatePreservesOriginal) {
    storage.set("k", StringValue("small"));
    TestStorage limited{storage.memory_usage()};
    limited.set("k", StringValue("small"));

    EXPECT_FALSE(limited.set("k", StringValue(std::string(4096, 'x'))));

    auto v = limited.get("k");
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(std::get<StringType>(*v).data, "small");
}

TEST_F(StorageTest, ChangingLimitAppliesImmediatelyToNewWrites) {
    EXPECT_EQ(storage.get_maxmemory(), 0_b);
    ASSERT_TRUE(storage.set("key", StringValue("value")));
    storage.set_maxmemory(storage.memory_usage());
    EXPECT_EQ(storage.get_maxmemory(), storage.memory_usage());
    EXPECT_FALSE(storage.set("other", StringValue("value")));

    ASSERT_TRUE(storage.erase("key"));
    ASSERT_TRUE(storage.set("other", StringValue("value")));
    storage.set_maxmemory(0_b);
    EXPECT_TRUE(storage.set("key", StringValue("value")));
}

TEST_F(StorageTest, TakeAccountsForValueBeforeMove) {
    storage.set("key", StringValue(std::string(4096, 'a')));
    ASSERT_TRUE(storage.take("key"));
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
}

TEST_F(StorageTest, UpdateKeepsAbsoluteDeadline) {
    storage.set("key", StringValue("v"), ms{100});
    FakeClock::advance(ms{50});
    ASSERT_TRUE(storage.update("key", StringValue("other")));
    EXPECT_EQ(storage.remaining_ttl("key"), ms{50});
    FakeClock::advance(ms{50});
    storage.active_expire_cycle();
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
}

TEST_F(StorageTest, UpdateAfterExpiryDoesNotKeepTheOldDeadline) {
    ASSERT_TRUE(storage.set("key", StringValue("old"), ms{10}));
    const auto usage = storage.memory_usage();
    storage.set_maxmemory(usage);
    FakeClock::advance(ms{10});

    ASSERT_TRUE(storage.update("key", StringValue("new")));
    EXPECT_FALSE(storage.time_until_next_expiry());
    storage.active_expire_cycle();

    ASSERT_TRUE(storage.exists("key"));
    EXPECT_EQ(std::get<StringType>(*storage.peek("key")).data, "new");
    EXPECT_EQ(storage.memory_usage(), usage);
}

TEST_F(StorageTest, ReplacingOrDeletingKeyCancelsScheduledExpiry) {
    ASSERT_TRUE(storage.set("k", StringValue("v"), ms{10}));
    for (int i = 1; i <= 500; ++i) {
        ASSERT_TRUE(storage.expire("k", ms{i}));
    }
    EXPECT_EQ(storage.time_until_next_expiry(), ms{500});
    ASSERT_TRUE(storage.set("k", StringValue("new")));
    EXPECT_FALSE(storage.time_until_next_expiry());
    FakeClock::advance(ms{500});
    storage.active_expire_cycle();
    ASSERT_TRUE(storage.exists("k"));

    ASSERT_TRUE(storage.expire("k", ms{10}));
    ASSERT_TRUE(storage.erase("k"));
    EXPECT_FALSE(storage.time_until_next_expiry());
}

TEST_F(StorageTest, SharedDeadlinesAreIndependent) {
    storage.set("a", StringValue("a"), ms{50});
    storage.set("b", StringValue("b"), ms{50});
    storage.set("c", StringValue("c"), ms{50});
    ASSERT_TRUE(storage.expire("b", ms{100}));
    FakeClock::advance(ms{50});
    storage.active_expire_cycle();
    EXPECT_EQ(storage.size(), 1u);
    EXPECT_TRUE(storage.exists("b"));
    EXPECT_EQ(storage.time_until_next_expiry(), ms{50});
}

TEST_F(StorageTest, RemoveMembersPreservesDeadlineAndAccountsForDuplicates) {
    SetType members;
    members.add("first");
    members.add("second");
    ASSERT_TRUE(storage.set("set", std::move(members), ms{50}));
    storage.set_maxmemory(storage.memory_usage());
    FakeClock::advance(ms{10});

    auto removed = storage.remove_members("set", std::array{"first", "missing", "first"});
    ASSERT_TRUE(removed);
    EXPECT_EQ(*removed, 1u);
    EXPECT_EQ(storage.memory_usage("set"), storage.memory_usage());
    EXPECT_LT(storage.memory_usage(), storage.get_maxmemory());
    EXPECT_EQ(storage.remaining_ttl("set"), ms{40});

    EXPECT_EQ(storage.remove_members("set", std::array{"second"}).value(), 1u);
    EXPECT_FALSE(storage.exists("set"));
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
    EXPECT_FALSE(storage.time_until_next_expiry());
}

TEST_F(StorageTest, PopWorksAfterLimitIsLoweredBelowUsage) {
    using ListEnd = TestStorage::ListEnd;
    ListType items;
    items.r_push("first");
    items.r_push("second");
    items.r_push("third");
    ASSERT_TRUE(storage.set("list", std::move(items), ms{50}));
    storage.set_maxmemory(MemoryUnit{1});

    const auto initial_usage = storage.memory_usage();
    EXPECT_TRUE(storage.pop("list", ListEnd::Right, 0).value().empty());
    EXPECT_EQ(storage.memory_usage(), initial_usage);
    EXPECT_EQ(storage.pop("list", ListEnd::Left).value(), "first");
    EXPECT_EQ(storage.memory_usage("list"), storage.memory_usage());
    EXPECT_LT(storage.memory_usage(), initial_usage);
    EXPECT_EQ(storage.remaining_ttl("list"), ms{50});

    auto result = storage.pop("list", ListEnd::Right, 3);
    ASSERT_TRUE(result);
    EXPECT_THAT(*result, testing::ElementsAre("third", "second"));
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
    EXPECT_FALSE(storage.time_until_next_expiry());
}

TEST_F(StorageTest, RemovalIgnoresExpiredValuesBeforeTypeCheck) {
    ASSERT_TRUE(storage.set("key", StringValue("value"), ms{5}));
    storage.set_maxmemory(storage.memory_usage());
    FakeClock::advance(ms{5});

    EXPECT_EQ(storage.remove_members("key", std::array{"member"}).value(), 0u);
    EXPECT_FALSE(storage.pop("key", TestStorage::ListEnd::Left).value());
    EXPECT_TRUE(storage.pop("missing", TestStorage::ListEnd::Right, 2).value().empty());

    storage.active_expire_cycle();
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
    EXPECT_EQ(storage.size(), 0u);
}

TEST_F(StorageTest, SetGrowthChargesOnlyDistinctMembersAtCapacityBoundary) {
    SetType initial;
    for (int index = 0; index < 12; ++index) {
        initial.add(std::to_string(index));
    }

    ASSERT_TRUE(storage.set("set", initial, ms{50}));
    const auto usage = storage.memory_usage();
    auto expanded = initial;
    expanded.add("new");
    const auto growth = GetBytes(expanded) - GetBytes(initial);
    ASSERT_GT(growth, 4u);

    const std::array members{"1", "new", "new", "5"};
    storage.set_maxmemory(usage + MemoryUnit{growth - 1});
    auto rejected = storage.add_members("set", members);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error(), TestStorage::ModifyError::OutOfMemory);
    EXPECT_EQ(storage.memory_usage(), usage);
    EXPECT_FALSE(std::get<SetType>(*storage.peek("set")).is_member("new"));
    EXPECT_EQ(storage.remaining_ttl("set"), ms{50});

    storage.set_maxmemory(usage + MemoryUnit{growth});
    EXPECT_EQ(storage.add_members("set", members).value(), 1u);
    EXPECT_EQ(storage.memory_usage(), storage.get_maxmemory());
    EXPECT_EQ(storage.add_members("set", members).value(), 0u);
    EXPECT_EQ(storage.add_members("set", std::array{"new"}).value(), 0u);
    EXPECT_EQ(storage.remaining_ttl("set"), ms{50});
}

TEST_F(StorageTest, SetGrowthMatchesActualUsageAcrossMultipleResizes) {
    SetType initial;
    initial.add("existing");
    ASSERT_TRUE(storage.set("set", initial));
    std::vector<std::string> members;
    SetType expanded = initial;
    for (int index = 0; index < 500; ++index) {
        members.push_back(std::to_string(index));
        expanded.add(members.back());
    }

    const auto limit = storage.memory_usage() + MemoryUnit{GetBytes(expanded) - GetBytes(initial)};
    storage.set_maxmemory(limit);
    EXPECT_EQ(storage.add_members("set", members).value(), members.size());
    EXPECT_EQ(storage.memory_usage(), limit);
    EXPECT_EQ(storage.memory_usage("set"), limit);
}

TEST_F(StorageTest, ListPushChecksWholeBatchBeforeChangingEitherEnd) {
    using ListEnd = TestStorage::ListEnd;
    ListType list;
    list.r_push("original");
    ASSERT_TRUE(storage.set("list", list, ms{50}));
    const auto usage = storage.memory_usage();
    const std::array values{"", "last"};
    const size_t growth = 2 * sizeof(std::string) + 4;

    storage.set_maxmemory(usage + MemoryUnit{growth - 1});
    for (auto end : {ListEnd::Left, ListEnd::Right}) {
        auto rejected = storage.push("list", end, values);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error(), TestStorage::ModifyError::OutOfMemory);
        EXPECT_EQ(storage.memory_usage(), usage);
        EXPECT_EQ(storage.remaining_ttl("list"), ms{50});
        EXPECT_THAT(std::get<ListType>(*storage.peek("list")).range(0, -1), testing::ElementsAre("original"));
    }

    storage.set_maxmemory(usage + MemoryUnit{growth});
    EXPECT_EQ(storage.push("list", ListEnd::Left, values).value(), 3u);
    EXPECT_EQ(storage.memory_usage(), storage.get_maxmemory());
    EXPECT_EQ(storage.remaining_ttl("list"), ms{50});
    EXPECT_THAT(std::get<ListType>(*storage.peek("list")).range(0, -1), testing::ElementsAre("last", "", "original"));
}

TEST_F(StorageTest, IndependentDeadlinesAfterCopyAndRehash) {
    for (int index = 0; index < 2048; ++index) {
        ASSERT_TRUE(storage.set(std::to_string(index), StringValue("value"), ms{index % 2 ? 10 : 20}));
    }

    auto copy = storage;
    ASSERT_TRUE(copy.expire("1", ms{30}));
    ASSERT_TRUE(copy.set("3", StringValue("persistent")));
    ASSERT_TRUE(copy.erase("5"));
    ASSERT_TRUE(copy.set("new", StringValue("value"), ms{15}));

    FakeClock::advance(ms{10});
    storage.active_expire_cycle();
    copy.active_expire_cycle();
    EXPECT_EQ(storage.size(), 1024u);
    EXPECT_EQ(copy.size(), 1027u);
    EXPECT_EQ(copy.time_until_next_expiry(), ms{5});
    EXPECT_EQ(storage.time_until_next_expiry(), ms{10});

    storage.flush();
    ASSERT_TRUE(storage.set("fresh", StringValue("entry"), ms{5}));
    FakeClock::advance(ms{20});
    storage.active_expire_cycle();
    copy.active_expire_cycle();
    EXPECT_EQ(storage.size(), 0u);
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
    EXPECT_EQ(copy.size(), 1u);
    EXPECT_EQ(copy.memory_usage("3"), copy.memory_usage());
    EXPECT_FALSE(copy.time_until_next_expiry());
}

TEST_F(StorageTest, ListEditsChargeOnlyGrowthAndPreserveExpiry) {
    using Error = TestStorage::ListEditError;
    ListType items;
    items.r_push("pivot");
    items.r_push("old");
    ASSERT_TRUE(storage.set("items", std::move(items), ms{50}));
    const auto initial = storage.memory_usage();
    storage.set_maxmemory(initial + MemoryUnit{1});

    EXPECT_EQ(storage.set_list_item("items", -1, "longer"), std::unexpected{Error::OutOfMemory});
    EXPECT_EQ(storage.set_list_item("items", 10, "longer"), std::unexpected{Error::IndexOutOfRange});
    EXPECT_EQ(storage.insert_list_item("items", false, "absent", "new"), std::unexpected{Error::MissingPivot});
    EXPECT_EQ(storage.insert_list_item("items", false, "pivot", "new"), std::unexpected{Error::OutOfMemory});
    EXPECT_EQ(storage.memory_usage(), initial);
    EXPECT_EQ(storage.remaining_ttl("items"), ms{50});
    EXPECT_THAT(std::get<ListType>(*storage.peek("items")).range(0, -1), testing::ElementsAre("pivot", "old"));

    ASSERT_TRUE(storage.set_list_item("items", -1, "four"));
    EXPECT_EQ(storage.memory_usage(), storage.get_maxmemory());
    storage.set_maxmemory(MemoryUnit{1});
    ASSERT_TRUE(storage.set_list_item("items", -1, "x"));
    EXPECT_EQ(storage.memory_usage(), initial - MemoryUnit{2});

    const auto exact = storage.memory_usage() + MemoryUnit{sizeof(std::string) + 3};
    storage.set_maxmemory(exact);
    EXPECT_EQ(storage.insert_list_item("items", false, "pivot", "new").value(), 3u);
    EXPECT_EQ(storage.memory_usage(), exact);
    EXPECT_EQ(storage.memory_usage("items"), exact);
    EXPECT_THAT(std::get<ListType>(*storage.peek("items")).range(0, -1), testing::ElementsAre("pivot", "new", "x"));

    FakeClock::advance(ms{50});
    storage.active_expire_cycle();
    EXPECT_EQ(storage.memory_usage().bytes(), 0u);
}

TEST_F(StorageTest, ListEditsDoNotReviveExpiredValues) {
    using Error = TestStorage::ListEditError;
    ASSERT_TRUE(storage.set("key", StringValue("value"), ms{1}));
    EXPECT_EQ(storage.set_list_item("key", 0, "x"), std::unexpected{Error::WrongType});
    EXPECT_EQ(storage.insert_list_item("key", true, "pivot", "x"), std::unexpected{Error::WrongType});

    FakeClock::advance(ms{1});
    EXPECT_EQ(storage.set_list_item("key", 0, "x"), std::unexpected{Error::MissingKey});
    EXPECT_EQ(storage.insert_list_item("key", true, "pivot", "x"), std::unexpected{Error::MissingKey});
    EXPECT_FALSE(storage.exists("key"));
}

TEST_F(StorageTest, MoveChecksNetGrowthAndPreservesBothDeadlines) {
    SetType source;
    source.add("keep");
    source.add("transfer");
    SetType destination;
    for (size_t index = 0; index < 12; ++index) {
        destination.add(std::to_string(index));
    }

    ASSERT_TRUE(storage.set("source", source, ms{50}));
    ASSERT_TRUE(storage.set("target", destination, ms{80}));
    const auto before = storage.memory_usage();
    const auto original = GetBytes(source) + GetBytes(destination);
    ASSERT_TRUE(SetType::move(source, destination, "transfer"));
    const auto after = GetBytes(source) + GetBytes(destination);
    ASSERT_GT(after, original);

    storage.set_maxmemory(before + MemoryUnit{after - original - 1});
    auto rejected = storage.move_member("source", "target", "transfer");
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error(), TestStorage::ModifyError::OutOfMemory);
    EXPECT_TRUE(std::get<SetType>(*storage.peek("source")).is_member("transfer"));
    EXPECT_FALSE(std::get<SetType>(*storage.peek("target")).is_member("transfer"));
    EXPECT_EQ(storage.memory_usage(), before);
    EXPECT_EQ(storage.remaining_ttl("source"), ms{50});
    EXPECT_EQ(storage.remaining_ttl("target"), ms{80});

    storage.set_maxmemory(before + MemoryUnit{after - original});
    EXPECT_TRUE(storage.move_member("source", "target", "transfer").value());
    EXPECT_EQ(storage.memory_usage(), storage.get_maxmemory());
    EXPECT_EQ(storage.memory_usage(), *storage.memory_usage("source") + *storage.memory_usage("target"));
    EXPECT_EQ(storage.remaining_ttl("source"), ms{50});
    EXPECT_EQ(storage.remaining_ttl("target"), ms{80});
}

TEST_F(StorageTest, MoveLastMemberReusesBudgetAndCancelsExpiredDestination) {
    SetType source;
    source.add("member");
    ASSERT_TRUE(storage.set("source", source, ms{20}));
    ASSERT_TRUE(storage.set("target", StringValue("stale"), ms{5}));
    storage.set_maxmemory(*storage.memory_usage("source"));
    FakeClock::advance(ms{5});

    ASSERT_TRUE(storage.move_member("source", "target", "member").value());
    EXPECT_FALSE(storage.exists("source"));
    EXPECT_EQ(storage.memory_usage(), *storage.memory_usage("target"));
    EXPECT_FALSE(storage.time_until_next_expiry());
    FakeClock::advance(ms{30});
    storage.active_expire_cycle();
    EXPECT_TRUE(std::get<SetType>(*storage.peek("target")).is_member("member"));
}

TEST_F(StorageTest, MoveDuplicateOnlyReleasesSourceMemory) {
    SetType members;
    members.add("duplicate");
    ASSERT_TRUE(storage.set("first", members, ms{5}));
    ASSERT_TRUE(storage.set("second", members, ms{15}));
    const auto target_usage = *storage.memory_usage("second");
    storage.set_maxmemory(target_usage);

    EXPECT_TRUE(storage.move_member("first", "second", "duplicate").value());
    EXPECT_FALSE(storage.exists("first"));
    EXPECT_EQ(storage.memory_usage(), target_usage);
    EXPECT_EQ(storage.remaining_ttl("second"), ms{15});
    EXPECT_EQ(storage.time_until_next_expiry(), ms{15});
}

TEST_F(StorageTest, GeneratedStringsLiveUntilInsertedOrRemoved) {
    auto values = std::views::iota(0, 5) | std::views::transform([](int index) {
        return std::string(80, 'a' + index % 2);
    });

    ASSERT_EQ(storage.add_members("set", values).value(), 2u);
    EXPECT_TRUE(std::get<SetType>(*storage.peek("set")).is_member(std::string(80, 'b')));
    EXPECT_EQ(storage.remove_members("set", values).value(), 2u);
    EXPECT_FALSE(storage.exists("set"));

    ASSERT_EQ(storage.push("list", TestStorage::ListEnd::Right, values).value(), 5u);
    EXPECT_EQ(std::get<ListType>(*storage.peek("list")).index(1), std::string(80, 'b'));
}

TEST_F(StorageTest, GeneratedDuplicatesAreCountedOnceAtExactLimit) {
    SetType initial;
    initial.add("original");
    ASSERT_TRUE(storage.set("set", initial, ms{50}));
    auto values = std::views::iota(0, 6) | std::views::transform([](int index) {
        return std::string(120, 'a' + index % 2);
    });

    const auto usage = storage.memory_usage();
    storage.set_maxmemory(usage + MemoryUnit{241});
    EXPECT_EQ(storage.add_members("set", values), std::unexpected{TestStorage::ModifyError::OutOfMemory});
    EXPECT_EQ(storage.memory_usage(), usage);
    EXPECT_EQ(storage.remaining_ttl("set"), ms{50});

    storage.set_maxmemory(usage + MemoryUnit{242});
    EXPECT_EQ(storage.add_members("set", values).value(), 2u);
    EXPECT_EQ(storage.memory_usage(), storage.get_maxmemory());
    EXPECT_EQ(storage.add_members("set", values).value(), 0u);
}

} // namespace
