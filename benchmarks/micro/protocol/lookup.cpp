#include <benchmark/benchmark.h>

#include <bit>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "containers/hash_map/hashmap.hpp"
#include "protocol/request/lexer/lexer.hpp"
#include "protocol/request/parser/parser.hpp"
#include "valstore/valstore.hpp"

namespace {

std::vector<std::string> MakeKeys(unsigned count) {
    const unsigned width = std::bit_width(count - 1);
    const std::string prefix = "prefix_" + std::string(64, 'x');

    std::vector<std::string> keys;
    keys.reserve(count);
    for (unsigned index = 0; index < count; ++index) {
        auto& key = keys.emplace_back(prefix);
        for (unsigned bit = width; bit > 0; --bit) {
            key += (index >> (bit - 1)) & 1 ? "ba" : "ab";
        }
    }

    return keys;
}

template <typename Operation>
void Measure(benchmark::State& state, const std::vector<std::string>& inputs, Operation operation) {
    size_t index = 0;
    for (auto _ : state) {
        auto result = operation(std::string_view{inputs[index]});
        benchmark::DoNotOptimize(result);

        if (++index == inputs.size()) {
            index = 0;
        }
    }

    state.SetItemsProcessed(state.iterations());
}

void HashKey(benchmark::State& state) {
    const auto keys = MakeKeys(state.range(0));
    Measure(state, keys, valstore::hashmap::Hash<std::string_view>{});
}

void FindKey(benchmark::State& state) {
    const auto keys = MakeKeys(state.range(0));
    valstore::hashmap::HashMap<std::string, int> index;
    index.reserve(keys.size());
    for (const auto& key : keys) {
        index.emplace(key, 1);
    }

    if (index.size() != keys.size()) {
        state.SkipWithError("Expected distinct keys");
        return;
    }

    Measure(state, keys, [&](std::string_view key) { return index.contains(key); });
}

void ParseGet(benchmark::State& state) {
    auto commands = MakeKeys(state.range(0));
    for (auto& command : commands) {
        command.insert(0, "GET ");
    }

    valstore::parser::detail::Lexer lexer;
    const auto parse = [&](std::string_view line) {
        valstore::parser::Parser parser{lexer.tokenize(line)};
        return parser.parse<std::string_view, std::string_view>();
    };

    const auto initial = parse(commands.front());
    if (!initial || std::get<0>(*initial) != "GET" || std::get<1>(*initial) != commands.front().substr(4)) {
        state.SkipWithError("Unexpected GET arguments");
        return;
    }

    Measure(state, commands, parse);
}

void ExecuteGet(benchmark::State& state) {
    auto commands = MakeKeys(state.range(0));
    valstore::Database database;
    for (auto& key : commands) {
        if (!database.execute("SET " + key + " value").is<valstore::Reply::Ok>()) {
            state.SkipWithError("Failed to populate database");
            return;
        }
        key.insert(0, "GET ");
    }

    const auto reply = database.execute(commands.front());
    const auto* value = reply.get_if<valstore::Reply::String>();
    if (!value || value->value != "value") {
        state.SkipWithError("Unexpected GET reply");
        return;
    }

    Measure(state, commands, [&](std::string_view line) { return database.execute(line); });
}

BENCHMARK(HashKey)->Arg(4096)->Arg(40960);
BENCHMARK(FindKey)->Arg(4096)->Arg(40960);
BENCHMARK(ParseGet)->Arg(4096)->Arg(40960);
BENCHMARK(ExecuteGet)->Arg(4096)->Arg(40960);

} // namespace
