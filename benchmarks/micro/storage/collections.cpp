#include <benchmark/benchmark.h>

#include <array>
#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "database/storage/storage.hpp"

namespace {

using valstore::storage::MemoryUnit;
using valstore::storage::Storage;
using valstore::storage::types::ListType;
using valstore::storage::types::SetType;
using valstore::storage::types::StringType;

constexpr size_t kBatchSize = 32;

std::vector<std::string> MakeMembers(size_t count) {
    std::vector<std::string> members;
    members.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        members.push_back("member:" + std::to_string(index));
    }

    return members;
}

template <typename Collection>
Collection MakeCollection(const std::vector<std::string>& members) {
    Collection collection;
    for (const auto& member : members) {
        if constexpr (std::same_as<Collection, SetType>) {
            collection.add(member);
        } else if constexpr (std::same_as<Collection, ListType>) {
            collection.r_push(member);
        } else {
            collection.set(member, StringType{"value"});
        }
    }

    return collection;
}

template <typename Collection>
void Find(benchmark::State& state, bool hit) {
    const auto members = MakeMembers(state.range(0));
    const auto collection = MakeCollection<Collection>(members);
    const auto queries = MakeMembers(members.size() * 2);
    const auto contains = [&](const std::string& key) {
        if constexpr (std::same_as<Collection, SetType>) {
            return collection.is_member(key);
        } else {
            return collection.peek(key) != nullptr;
        }
    };

    const size_t offset = hit ? 0 : members.size();
    for (size_t index = 0; index < members.size(); ++index) {
        if (contains(queries[offset + index]) != hit) {
            state.SkipWithError("Unexpected lookup result");
            return;
        }
    }

    size_t index = 0;
    for (auto _ : state) {
        auto found = contains(queries[offset + index]);
        benchmark::DoNotOptimize(found);

        if (++index == members.size()) {
            index = 0;
        }
    }
}

template <typename Collection, typename Operation>
void RemoveBatch(benchmark::State& state, Operation remove) {
    const auto members = MakeMembers(state.range(0));
    const auto initial = MakeCollection<Collection>(members);
    Storage<> storage;
    const bool limited = state.range(1);
    size_t removed = 0;

    for (auto _ : state) {
        state.PauseTiming();
        storage.set_maxmemory(MemoryUnit{});
        storage.set("collection", initial);
        if (limited) {
            storage.set_maxmemory(storage.memory_usage());
        }
        state.ResumeTiming();

        for (size_t index = 0; index < kBatchSize; ++index) {
            removed += remove(storage, members[index]);
        }
        benchmark::DoNotOptimize(removed);
    }

    if (removed != state.iterations() * kBatchSize) {
        state.SkipWithError("Unexpected removal count");
    }
    state.SetItemsProcessed(state.iterations() * kBatchSize);
}

void RemoveMembers(benchmark::State& state) {
    RemoveBatch<SetType>(state, [](Storage<>& storage, std::string_view member) {
        return storage.remove_members("collection", std::array{member}).value();
    });
}

void PopFront(benchmark::State& state) {
    RemoveBatch<ListType>(state, [](Storage<>& storage, std::string_view) {
        return storage.pop("collection", Storage<>::ListEnd::Left).value().has_value();
    });
}

template <typename Collection>
void Erase(benchmark::State& state) {
    const auto members = MakeMembers(state.range(0));
    size_t removed = 0;
    std::optional<Collection> current;

    for (auto _ : state) {
        state.PauseTiming();
        auto& collection = current.emplace(MakeCollection<Collection>(members));
        state.ResumeTiming();

        for (const auto& member : members) {
            if constexpr (std::same_as<Collection, SetType>) {
                removed += collection.remove(member);
            } else {
                removed += collection.erase(member);
            }
        }
        benchmark::DoNotOptimize(removed);
    }

    if (removed != state.iterations() * members.size()) {
        state.SkipWithError("Unexpected removal count");
    }
    state.SetItemsProcessed(state.iterations() * members.size());
}

BENCHMARK_CAPTURE(Find<SetType>, Hit, true)->Arg(64)->Arg(4096);
BENCHMARK_CAPTURE(Find<SetType>, Miss, false)->Arg(64)->Arg(4096);
BENCHMARK_CAPTURE(Find<Storage<>>, Hit, true)->Arg(64)->Arg(4096);
BENCHMARK_CAPTURE(Find<Storage<>>, Miss, false)->Arg(64)->Arg(4096);
BENCHMARK_TEMPLATE(Erase, SetType)->Arg(64)->Arg(4096);
BENCHMARK_TEMPLATE(Erase, Storage<>)->Arg(64)->Arg(4096)->Arg(10000);
BENCHMARK(RemoveMembers)->ArgsProduct({{64, 4096}, {0, 1}})->Iterations(40);
BENCHMARK(PopFront)->ArgsProduct({{64, 4096}, {0, 1}})->Iterations(40);

} // namespace
