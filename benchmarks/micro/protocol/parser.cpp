#include <benchmark/benchmark.h>

#include <algorithm>
#include <string>
#include <tuple>
#include <string_view>

#include "database/commands/registry.hpp"
#include "protocol/request/lexer/lexer.hpp"
#include "protocol/request/parser/parser.hpp"
#include "valstore/valstore.hpp"

namespace {

using valstore::parser::Parser;
using valstore::parser::detail::Lexer;

std::string MakeArguments(int count) {
    std::string arguments;
    for (int index = 0; index < count; ++index) {
        arguments += " member_with_a_long_prefix_" + std::to_string(index);
    }

    return arguments;
}

void Tokenize(benchmark::State& state, std::string input, size_t count) {
    Lexer lexer;
    if (lexer.tokenize(input).size() != count) {
        state.SkipWithError("Incorrect argument count");
        return;
    }

    for (auto _ : state) {
        auto tokens = lexer.tokenize(input);
        benchmark::DoNotOptimize(tokens);
    }
}

void ScanToken(benchmark::State& state, bool quoted) {
    const std::string value(state.range(0), 'x');
    const auto input = quoted ? R"(SET key ")" + value + '"' : "SET key " + value;
    Lexer lexer;
    const auto initial = lexer.tokenize(input);
    const bool empty_word = !quoted && value.empty();
    if (initial.size() != (empty_word ? 2 : 3) || (!empty_word && initial.back().value() != value)) {
        state.SkipWithError("Incorrect token");
        return;
    }

    for (auto _ : state) {
        auto tokens = lexer.tokenize(input);
        benchmark::DoNotOptimize(tokens);
    }

    state.SetBytesProcessed(state.iterations() * input.size());
}

void ReadKey(benchmark::State& state) {
    valstore::Database database;
    const std::string key(state.range(0), 'k');
    const auto input = "GET " + key;
    static_cast<void>(database.execute("SET " + key + " value"));
    const auto initial = database.execute(input);
    const auto* result = initial.get_if<valstore::Reply::String>();
    if (!result || result->value != "value") {
        state.SkipWithError("Incorrect GET result");
        return;
    }

    for (auto _ : state) {
        auto reply = database.execute(input);
        benchmark::DoNotOptimize(reply);
    }
}

void ParseNumbers(benchmark::State& state) {
    Lexer lexer;
    const auto tokens = lexer.tokenize("key 123 -4.25");
    const auto initial = Parser{tokens}.parse<std::string_view, int, double>();
    if (!initial || *initial != std::tuple{"key", 123, -4.25}) {
        state.SkipWithError("Incorrect numeric arguments");
        return;
    }

    for (auto _ : state) {
        Parser parser{tokens};
        auto arguments = parser.parse<std::string_view, int, double>();
        benchmark::DoNotOptimize(arguments);
    }
}

void ParseStrings(benchmark::State& state) {
    Lexer lexer;
    const auto input = MakeArguments(state.range(0));
    const auto tokens = lexer.tokenize(input);
    const auto initial = Parser{tokens}.parse<valstore::parser::StringArguments>();
    if (!initial || std::ranges::ssize(std::get<0>(*initial)) != state.range(0)) {
        state.SkipWithError("Incorrect string argument count");
        return;
    }

    for (auto _ : state) {
        Parser parser{tokens};
        auto arguments = parser.parse<valstore::parser::StringArguments>();
        benchmark::DoNotOptimize(arguments);
    }
}

void LookupCommand(benchmark::State& state) {
    const auto& registry = valstore::commands::DefaultRegistry();
    if (!registry.find("EXISTS")) {
        state.SkipWithError("EXISTS is missing");
        return;
    }

    for (auto _ : state) {
        auto handler = registry.find("EXISTS");
        benchmark::DoNotOptimize(handler);
    }
}

void Execute(benchmark::State& state, std::string command) {
    valstore::Database database;
    const auto input = command + MakeArguments(state.range(0));
    const auto setup = database.execute("SADD members initial");
    const auto initial = database.execute(input);
    const auto* count = initial.get_if<valstore::Reply::Integer>();
    const auto* array = initial.get_if<valstore::Reply::Array>();
    const bool valid = command == "MGET"
        ? array && std::ssize(array->elements) == state.range(0)
            && std::ranges::none_of(array->elements, [](const auto& item) { return item.has_value(); })
        : count && count->value == 0;
    if (!setup.is<valstore::Reply::Integer>() || !valid) {
        state.SkipWithError("Unexpected command reply");
        return;
    }

    for (auto _ : state) {
        auto reply = database.execute(input);
        benchmark::DoNotOptimize(reply);
    }
}

void FormatArray(benchmark::State& state) {
    valstore::Database database;
    const auto reply = database.execute("MGET" + MakeArguments(state.range(0)));
    const auto* array = reply.get_if<valstore::Reply::Array>();
    if (!array || std::ssize(array->elements) != state.range(0) || valstore::formatter::Format(reply).empty()) {
        state.SkipWithError("Invalid array reply");
        return;
    }

    for (auto _ : state) {
        auto output = valstore::formatter::Format(reply);
        benchmark::DoNotOptimize(output);
    }
}

BENCHMARK_CAPTURE(Tokenize, Short, "GET key", 2);
BENCHMARK_CAPTURE(Tokenize, Quoted, R"(SET key "two words")", 3);
BENCHMARK_CAPTURE(Tokenize, Escaped, R"(SET key "two\nwords")", 3);
BENCHMARK_CAPTURE(Tokenize, Long, "EXISTS" + MakeArguments(128), 129);
constexpr auto kTokenLengths = [](auto* benchmark) {
    for (int length : {0, 15, 16, 31, 32, 64, 4096}) {
        benchmark->Arg(length);
    }
};

BENCHMARK_CAPTURE(ScanToken, Word, false)->Apply(kTokenLengths);
BENCHMARK_CAPTURE(ScanToken, Quoted, true)->Apply(kTokenLengths);
BENCHMARK(ReadKey)->Arg(8)->Arg(32)->Arg(96)->Arg(4096);
BENCHMARK(ParseNumbers);
BENCHMARK(ParseStrings)->Arg(1)->Arg(8)->Arg(128);
BENCHMARK(LookupCommand);
BENCHMARK_CAPTURE(Execute, Exists, "EXISTS")->Arg(1)->Arg(8)->Arg(128);
BENCHMARK_CAPTURE(Execute, MultiGet, "MGET")->Arg(1)->Arg(8)->Arg(128);
BENCHMARK_CAPTURE(Execute, RemoveMembers, "SREM members")->Arg(1)->Arg(8)->Arg(128);
BENCHMARK(FormatArray)->Arg(1)->Arg(8)->Arg(128);

} // namespace
