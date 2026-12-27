#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

#include "containers/hash_map/hashmap.hpp"

namespace {

enum class Dataset { Sequential, Stride, Random, Strings };

template <Dataset dataset>
auto MakeKeys(size_t count) {
    if constexpr (dataset == Dataset::Strings) {
        std::vector<std::string> keys;
        keys.reserve(count);
        for (size_t index = 0; index < count; ++index) {
            keys.push_back("key:" + std::to_string(index));
        }

        return keys;
    } else {
        std::vector<uint64_t> keys(count);
        std::mt19937_64 random{42};
        for (size_t index = 0; index < count; ++index) {
            if constexpr (dataset == Dataset::Random) keys[index] = random();
            else keys[index] = index * (dataset == Dataset::Stride ? 16 : 1);
        }

        return keys;
    }
}

template <Dataset dataset>
using Key = std::conditional_t<dataset == Dataset::Strings, std::string, uint64_t>;

template <Dataset dataset>
using Table = valstore::hashmap::HashMap<Key<dataset>, int>;

template <Dataset dataset>
void Insert(benchmark::State& state) {
    const size_t count = state.range(0);
    const auto keys = MakeKeys<dataset>(count);
    const bool reserved = state.range(1);
    Table<dataset> table;

    for (auto _ : state) {
        state.PauseTiming();
        table = Table<dataset>{};
        if (reserved) table.reserve(count);
        state.ResumeTiming();

        for (const auto& key : keys) table.emplace(key, 1);
        benchmark::DoNotOptimize(table);
    }

    if (table.size() != count) state.SkipWithError("Unexpected insertion count");
    state.SetItemsProcessed(state.iterations() * count);
}

enum class Operation { Find, Erase, Iterate, Mixed };

template <Dataset dataset, Operation operation>
void Access(benchmark::State& state) {
    const size_t count = state.range(0);
    const auto keys = MakeKeys<dataset>(count * 2);
    std::vector<size_t> order(count);
    std::iota(order.begin(), order.end(), size_t{0});
    std::ranges::shuffle(order, std::mt19937{42});

    size_t expected_hits = count;
    if constexpr (operation == Operation::Find) {
        expected_hits = count * state.range(1) / 100;
        for (auto& index : order) {
            if (index >= expected_hits) index += count;
        }
    }

    Table<dataset> table;
    table.reserve(count);
    auto populate = [&] {
        table.clear();
        for (size_t index = 0; index < count; ++index) table.emplace(keys[index], 1);
    };
    populate();

    size_t total = 0;
    for (auto _ : state) {
        if constexpr (operation == Operation::Erase || operation == Operation::Mixed) {
            state.PauseTiming();
            populate();
            state.ResumeTiming();
        }

        size_t result = 0;
        if constexpr (operation == Operation::Iterate) {
            for (const auto& [key, value] : table) result += value;
        } else {
            for (size_t index : order) {
                if constexpr (operation == Operation::Erase) {
                    result += table.erase(keys[index]);
                } else if constexpr (operation == Operation::Mixed) {
                    if (index % 4 == 0) {
                        result += table.erase(keys[index]);
                        result += table.emplace(keys[index + count], 1).second;
                    } else {
                        result += table.contains(keys[index]);
                    }
                } else {
                    result += table.contains(keys[index]);
                }
            }
        }

        benchmark::DoNotOptimize(result);
        benchmark::ClobberMemory();
        total += result;
    }

    const size_t operations = count + (operation == Operation::Mixed ? (count + 3) / 4 : 0);
    const size_t expected = operation == Operation::Find ? expected_hits : operations;
    if (total != state.iterations() * expected) state.SkipWithError("Incorrect operation result");
    state.SetItemsProcessed(state.iterations() * operations);
}

constexpr auto kInsertCases = [](auto* benchmark) {
    benchmark->ArgsProduct({{512, 8192, 12943}, {0, 1}});
};

constexpr auto kFindCases = [](auto* benchmark) {
    benchmark->ArgsProduct({{512, 12943}, {0, 50, 100}});
};

BENCHMARK_TEMPLATE(Insert, Dataset::Sequential)->Name("Insert/Integer")->Args({8192, 0})->Args({8192, 1});
BENCHMARK_TEMPLATE(Insert, Dataset::Stride)->Name("Insert/Stride")->Args({8192, 0})->Args({8192, 1});
BENCHMARK_TEMPLATE(Insert, Dataset::Random)->Name("Insert/Random")->Apply(kInsertCases);
BENCHMARK_TEMPLATE(Insert, Dataset::Strings)->Name("Insert/Short")->Apply(kInsertCases);
BENCHMARK_TEMPLATE(Access, Dataset::Random, Operation::Find)->Name("Find/Random")->Apply(kFindCases);
BENCHMARK_TEMPLATE(Access, Dataset::Strings, Operation::Find)->Name("Find/Short")->Apply(kFindCases);
BENCHMARK_TEMPLATE(Access, Dataset::Random, Operation::Erase)->Name("Erase/Random")->Arg(512)->Arg(12943);
BENCHMARK_TEMPLATE(Access, Dataset::Strings, Operation::Erase)->Name("Erase/Short")->Arg(512)->Arg(12943);
BENCHMARK_TEMPLATE(Access, Dataset::Random, Operation::Iterate)->Name("Iterate/Random")->Arg(8192);
BENCHMARK_TEMPLATE(Access, Dataset::Strings, Operation::Iterate)->Name("Iterate/Short")->Arg(8192);
BENCHMARK_TEMPLATE(Access, Dataset::Random, Operation::Mixed)->Name("Mixed/Random")->Arg(512)->Arg(12943);
BENCHMARK_TEMPLATE(Access, Dataset::Strings, Operation::Mixed)->Name("Mixed/Short")->Arg(512)->Arg(12943)->Arg(1000000);

} // namespace
