#include <benchmark/benchmark.h>

#include <algorithm>
#include <chrono>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "database/storage/storage.hpp"

namespace {

using valstore::storage::Storage;
using valstore::storage::types::StringType;

constexpr size_t kPoolSize = 10000;

std::vector<std::string> MakeKeys(size_t count) {
    std::vector<std::string> keys;
    keys.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        keys.push_back("key:" + std::to_string(index));
    }

    return keys;
}

template <typename Operation>
void Measure(benchmark::State& state, Operation operation) {
    const auto keys = MakeKeys(kPoolSize);
    Storage<> storage;
    const std::string value(16, 'x');
    for (const auto& key : keys) {
        storage.set(key, StringType{value});
    }

    if (storage.size() != keys.size() || storage.exists("missing")) {
        state.SkipWithError("Unexpected key set");
        return;
    }

    std::vector<size_t> order(keys.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::shuffle(order, std::mt19937{42});

    size_t index = 0;
    for (auto _ : state) {
        auto result = operation(storage, keys[index], keys[order[index]], index);
        benchmark::DoNotOptimize(result);

        if (++index == keys.size()) {
            index = 0;
        }
    }

    state.SetItemsProcessed(state.iterations());
}

void Set(benchmark::State& state) {
    const std::string value(state.range(0), 'x');
    const auto deadline = state.range(1) ? std::optional{std::chrono::seconds{60}} : std::nullopt;
    Measure(state, [&](auto& storage, const auto& key, const auto&, size_t) {
        return storage.set(key, StringType{value}, deadline);
    });
}

void Get(benchmark::State& state, bool hit) {
    Measure(state, [hit](auto& storage, const auto&, const auto& key, size_t) {
        return storage.get(hit ? std::string_view{key} : std::string_view{"missing"});
    });
}

void Exists(benchmark::State& state) {
    Measure(state, [](auto& storage, const auto&, const auto& key, size_t) {
        return storage.exists(key);
    });
}

void Expire(benchmark::State& state) {
    Measure(state, [](auto& storage, const auto& key, const auto&, size_t) {
        return storage.expire(key, std::chrono::seconds{60});
    });
}

void Mixed(benchmark::State& state) {
    const size_t interval = 100 / state.range(0);
    const std::string value(16, 'x');
    Measure(state, [&](auto& storage, const auto& key, const auto& random_key, size_t index) {
        if (index % interval == 0) {
            return storage.set(key, StringType{value});
        }

        auto result = storage.get(random_key);
        benchmark::DoNotOptimize(result);
        return result.has_value();
    });
}

void Keys(benchmark::State& state) {
    const auto keys = MakeKeys(state.range(0));
    Storage<> storage;
    for (const auto& key : keys) {
        storage.set(key, StringType{"value"});
    }

    if (storage.keys().size() != keys.size()) {
        state.SkipWithError("Incorrect key count");
        return;
    }

    for (auto _ : state) {
        auto result = storage.keys();
        benchmark::DoNotOptimize(result);
    }

    state.SetItemsProcessed(state.iterations() * keys.size());
}

BENCHMARK(Set)->Args({16, 0})->Args({4096, 0})->Args({16, 1});
BENCHMARK_CAPTURE(Get, Hit, true);
BENCHMARK_CAPTURE(Get, Miss, false);
BENCHMARK(Exists);
BENCHMARK(Expire);
BENCHMARK(Mixed)->Arg(20)->Arg(50);
BENCHMARK(Keys)->Arg(100)->Arg(1000)->Arg(10000);

} // namespace
