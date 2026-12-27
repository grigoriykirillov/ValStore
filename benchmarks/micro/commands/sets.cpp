#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "valstore/valstore.hpp"

namespace {

using valstore::Database;
using valstore::MemoryUnit;
using valstore::Reply;

std::string Member(size_t index, size_t length) {
    auto number = std::to_string(index);
    return std::string(length - number.size(), 'x') + number;
}

bool Populate(Database& database, std::string_view key, size_t size, size_t length,
    size_t shared = 0, size_t offset = 0)
{
    std::string request = "SADD ";
    request += key;
    for (size_t index = 0; index < size; ++index) {
        request += ' ';
        request += Member(index < shared ? index : offset + index, length);
    }

    auto reply = database.execute(request);
    auto* count = reply.get_if<Reply::Integer>();
    return count && count->value == static_cast<int64_t>(size);
}

void Algebra(benchmark::State& state, std::string command) {
    const size_t first = state.range(0);
    const size_t other = state.range(1);
    const size_t count = state.range(2);
    const size_t shared = std::min(first, other) * state.range(3) / 100;
    const size_t length = state.range(4);
    size_t expected = first - shared;
    if (command == "SINTER") expected = shared;
    if (command == "SUNION") expected = first + (count - 1) * (other - shared);

    Database database;
    for (size_t index = 0; index < count; ++index) {
        const auto key = "set" + std::to_string(index);
        if (!Populate(database, key, index ? other : first, length, shared, index * std::max(first, other))) {
            state.SkipWithError("Failed to prepare set");
            return;
        }
        command += " " + key;
    }

    {
        auto check = database.execute(command);
        auto* result = check.get_if<Reply::Array>();
        if (!result || result->elements.size() != expected) {
            state.SkipWithError("Unexpected result size");
            return;
        }
    }

    for (auto _ : state) {
        auto reply = database.execute(command);
        benchmark::DoNotOptimize(reply);
    }
}

void ReadSet(benchmark::State& state, std::string command, bool expected = false) {
    Database database;
    if (!Populate(database, "items", state.range(0), state.range(1))) {
        state.SkipWithError("Failed to prepare set");
        return;
    }

    const auto initial = database.execute(command);
    const auto* members = initial.get_if<Reply::Array>();
    const auto* found = initial.get_if<Reply::Bool>();
    const bool valid = command.starts_with("SMEMBERS")
        ? members && members->elements.size() == static_cast<size_t>(state.range(0))
        : found && found->value == expected;
    if (!valid) {
        state.SkipWithError("Incorrect set query result");
        return;
    }

    for (auto _ : state) {
        auto reply = database.execute(command);
        benchmark::DoNotOptimize(reply);
    }
}

void Remove(benchmark::State& state) {
    constexpr size_t kBatchSize = 32;
    std::array<std::string, kBatchSize> requests;
    for (size_t index = 0; index < requests.size(); ++index) {
        requests[index] = "SREM items " + Member(index, 8);
    }

    Database database;
    size_t removed = 0;
    for (auto _ : state) {
        state.PauseTiming();
        database.clear();
        database.set_maxmemory({});
        if (!Populate(database, "items", state.range(0), 8)) {
            state.SkipWithError("Failed to prepare set");
            return;
        }
        if (state.range(1)) {
            database.set_maxmemory(database.memory_usage());
        }
        state.ResumeTiming();

        for (const auto& request : requests) {
            auto reply = database.execute(request);
            const auto* count = reply.get_if<Reply::Integer>();
            removed += count && count->value == 1;
        }
    }

    if (removed != state.iterations() * requests.size()) {
        state.SkipWithError("SREM did not remove one member per command");
    }
    state.SetItemsProcessed(removed);
}

void MixedInsert(benchmark::State& state) {
    Database database;
    const auto request = "SADD items xxxxxxx0 new1 new1 xxxxxxx1 new2";
    for (auto _ : state) {
        state.PauseTiming();
        database.clear();
        database.set_maxmemory({});
        if (!Populate(database, "items", 4096, 8)) {
            state.SkipWithError("Failed to prepare set");
            return;
        }

        if (state.range(0)) database.set_maxmemory(database.memory_usage() + MemoryUnit{10});
        state.ResumeTiming();

        auto reply = database.execute(request);
        const auto* count = reply.get_if<Reply::Integer>();
        if (!count || count->value != 2) {
            state.SkipWithError("Unexpected insertion count");
            return;
        }
    }
}

void MoveMember(benchmark::State& state) {
    Database database;
    if (!Populate(database, "left", state.range(0), 8) ||
        !Populate(database, "right", state.range(0), 8)) {
        state.SkipWithError("Failed to prepare sets");
        return;
    }

    static_cast<void>(database.execute("SADD left item"));
    if (state.range(1)) database.set_maxmemory(database.memory_usage() + MemoryUnit{4096});

    benchmark::IterationCount moved = 0;
    for (auto _ : state) {
        for (auto command : {"SMOVE left right item", "SMOVE right left item"}) {
            auto reply = database.execute(command);
            const auto* result = reply.get_if<Reply::Bool>();
            moved += result && result->value;
        }
    }

    if (moved != 2 * state.iterations()) state.SkipWithError("Transfer failed");
    state.SetItemsProcessed(2 * state.iterations());
}

constexpr auto kAlgebraCases = [](auto* benchmark) {
    for (int overlap : {0, 50, 100}) {
        benchmark->Args({4096, 4096, 2, overlap, 8});
    }
    benchmark->Args({4096, 4096, 2, 50, 128});
    benchmark->Args({4096, 4096, 8, 50, 8});
    benchmark->Args({40, 4000, 2, 50, 8});
    benchmark->Args({4000, 40, 2, 50, 8});
    benchmark->Args({1, 8, 4, 0, 8});
};

BENCHMARK_CAPTURE(Algebra, Difference, "SDIFF")->Apply(kAlgebraCases);
BENCHMARK_CAPTURE(Algebra, Intersection, "SINTER")->Apply(kAlgebraCases);
BENCHMARK_CAPTURE(Algebra, Union, "SUNION")->Apply(kAlgebraCases);
BENCHMARK_CAPTURE(ReadSet, Members, "SMEMBERS items")->ArgsProduct({{64, 4096}, {8, 128}});
BENCHMARK_CAPTURE(ReadSet, Hit, "SISMEMBER items xxxxxxx0", true)->Args({4096, 8});
BENCHMARK_CAPTURE(ReadSet, Miss, "SISMEMBER items xxxxxxxx")->Args({4096, 8});
BENCHMARK_CAPTURE(ReadSet, MissingKey, "SISMEMBER missing xxxxxxx0")->Args({4096, 8});
BENCHMARK(Remove)->ArgsProduct({{64, 4096}, {0, 1}})->Iterations(40);
BENCHMARK(MixedInsert)->Arg(0)->Arg(1)->Iterations(64);
BENCHMARK(MoveMember)->ArgsProduct({{64, 4096}, {0, 1}});

} // namespace
