#include <benchmark/benchmark.h>

#include <string>
#include <vector>

#include "valstore/valstore.hpp"

namespace {

using valstore::Database;
using valstore::MemoryUnit;
using valstore::Reply;

constexpr size_t kBatchSize = 32;

std::string Members(size_t first, size_t count) {
    std::string result;
    for (size_t index = 0; index < count; ++index) {
        result += " member:" + std::to_string(first + index);
    }

    return result;
}

void Grow(benchmark::State& state, std::string command, bool duplicates = false) {
    const size_t size = state.range(0);
    const bool limited = state.range(1);
    const bool reject = state.range(2);
    const auto setup = command + " collection" + Members(0, size);
    std::vector<std::string> requests;
    for (size_t index = 0; index < kBatchSize; ++index) {
        requests.push_back(command + " collection" + Members((duplicates ? 0 : size) + index, 1));
    }

    Database database;
    size_t errors = 0;
    for (auto _ : state) {
        state.PauseTiming();
        database.clear();
        database.set_maxmemory(MemoryUnit{});
        auto initial = database.execute(setup);
        if (!initial.is<Reply::Integer>() || initial.get_if<Reply::Integer>()->value != state.range(0)) {
            state.SkipWithError("Failed to prepare collection");
            break;
        }
        if (limited) {
            database.set_maxmemory(database.memory_usage() + MemoryUnit{reject ? 0u : 65536u});
        }
        state.ResumeTiming();

        for (const auto& request : requests) {
            auto reply = database.execute(request);
            errors += reply.is<Reply::Error>();
            benchmark::DoNotOptimize(reply);
        }
    }

    if (errors != (reject ? state.iterations() * kBatchSize : 0)) {
        state.SkipWithError("Unexpected number of rejected inserts");
    }
    state.SetItemsProcessed(state.iterations() * kBatchSize);
}

void Intersect(benchmark::State& state) {
    const size_t smaller = state.range(0);
    const size_t larger = state.range(1);
    const size_t overlap = state.range(2);
    Database database;
    static_cast<void>(database.execute("SADD large" + Members(0, larger)));
    static_cast<void>(database.execute("SADD small" + Members(larger - overlap, smaller)));

    const auto initial = database.execute("SINTER large small");
    const auto* result = initial.get_if<Reply::Array>();
    if (!result || result->elements.size() != overlap) {
        state.SkipWithError("Incorrect intersection size");
        return;
    }

    for (auto _ : state) {
        auto reply = database.execute("SINTER large small");
        benchmark::DoNotOptimize(reply);
    }
}

constexpr auto kGrowthCases = [](auto* benchmark) {
    for (int size : {64, 4096}) {
        benchmark->Args({size, 0, 0})->Args({size, 1, 0})->Args({size, 1, 1});
    }
};

constexpr auto kIntersectionCases = [](auto* benchmark) {
    benchmark->Args({8, 4096, 0})->Args({8, 4096, 8})->Args({256, 4096, 128});
    for (int size : {1024, 8192}) {
        benchmark->Args({size, 8192, 8})->Args({8192, 8192, size});
    }
};

BENCHMARK_CAPTURE(Grow, Set, "SADD")->Apply(kGrowthCases)->Iterations(32);
BENCHMARK_CAPTURE(Grow, Left, "LPUSH")->Apply(kGrowthCases)->Iterations(32);
BENCHMARK_CAPTURE(Grow, Right, "RPUSH")->Apply(kGrowthCases)->Iterations(32);
BENCHMARK_CAPTURE(Grow, Duplicate, "SADD", true)->Args({4096, 1, 0})->Iterations(32);
BENCHMARK(Intersect)->Apply(kIntersectionCases);

} // namespace
