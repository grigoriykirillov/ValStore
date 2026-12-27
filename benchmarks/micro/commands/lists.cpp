#include <benchmark/benchmark.h>

#include <array>
#include <string>

#include "valstore/valstore.hpp"

namespace {

std::string MakeRequest(size_t size, const std::string& key) {
    std::string input = "RPUSH " + key;
    for (size_t index = 0; index < size; ++index) {
        input += " item" + std::to_string(index);
    }

    return input;
}

void ReadRange(benchmark::State& state) {
    valstore::Database database;
    static_cast<void>(database.execute(MakeRequest(state.range(0), "items")));
    const auto request = "LRANGE items 0 " + std::to_string(state.range(1) - 1);

    {
        const auto initial = database.execute(request);
        const auto* range = initial.get_if<valstore::Reply::Array>();
        if (!range || range->elements.size() != static_cast<size_t>(state.range(1))) {
            state.SkipWithError("Incorrect range size");
            return;
        }
    }

    for (auto _ : state) {
        auto reply = database.execute(request);
        benchmark::DoNotOptimize(reply);
    }
}

enum class Edit { Insert, Replace, Pop };

template <Edit edit>
void EditList(benchmark::State& state) {
    const auto size = state.range(0);
    const auto middle = std::to_string(size / 2);
    constexpr size_t kBatchSize = 16;
    std::array<std::string, kBatchSize> setup;
    std::array<std::string, kBatchSize> requests;

    for (size_t index = 0; index < kBatchSize; ++index) {
        const auto key = "items" + std::to_string(index);
        setup[index] = MakeRequest(size, key);
        if constexpr (edit == Edit::Insert) {
            requests[index] = "LINSERT " + key + " BEFORE item" + middle + " extra";
        } else if constexpr (edit == Edit::Replace) {
            requests[index] = "LSET " + key + " " + middle + " replacement";
        } else {
            requests[index] = "LPOP " + key + " " + std::to_string(size);
        }
    }

    valstore::Database database;
    size_t errors = 0;
    for (auto _ : state) {
        state.PauseTiming();
        database.clear();
        database.set_maxmemory({});
        for (const auto& request : setup) {
            const auto initial = database.execute(request);
            const auto* length = initial.get_if<valstore::Reply::Integer>();
            if (!length || length->value != size) {
                state.SkipWithError("Failed to prepare list");
                return;
            }
        }
        if (state.range(1)) {
            database.set_maxmemory(database.memory_usage() + valstore::MemoryUnit{4096});
        }
        state.ResumeTiming();

        for (const auto& request : requests) {
            auto reply = database.execute(request);
            benchmark::DoNotOptimize(reply);
            errors += reply.is<valstore::Reply::Error>();
        }
    }

    if (errors) state.SkipWithError("List command failed");
    state.SetItemsProcessed(state.iterations() * kBatchSize);
}

constexpr auto kRangeCases = [](auto* benchmark) {
    benchmark->Args({64, 8});
    for (int size : {1024, 8192}) {
        benchmark->Args({size, 8})->Args({8192, size});
    }
    benchmark->Args({4096, 4096});
};

BENCHMARK(ReadRange)->Apply(kRangeCases);
BENCHMARK_TEMPLATE(EditList, Edit::Insert)->ArgsProduct({{64, 4096}, {0, 1}})->Iterations(8);
BENCHMARK_TEMPLATE(EditList, Edit::Replace)->ArgsProduct({{64, 4096}, {0, 1}})->Iterations(8);
BENCHMARK_TEMPLATE(EditList, Edit::Pop)->Args({64, 0})->Args({4096, 0})->Iterations(8);

} // namespace
