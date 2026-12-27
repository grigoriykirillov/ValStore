#include <benchmark/benchmark.h>

#include <algorithm>
#include <chrono>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "database/storage/storage.hpp"
#include "fake_clock.hpp"

namespace {

using Clock = valstore::storage::detail::FakeClock;
using Storage = valstore::storage::Storage<Clock>;
using valstore::storage::types::StringType;
using namespace std::chrono_literals;

enum class Operation { Schedule, Reschedule, Cancel, Expire };

struct Request {
    std::string key;
    Clock::duration deadline;
};

std::vector<Request> MakeRequests(size_t count, int distribution, bool long_keys) {
    std::vector<size_t> order(count);
    std::iota(order.begin(), order.end(), 1);
    if (distribution == 2) {
        std::ranges::shuffle(order, std::mt19937{2026});
    }

    const std::string prefix(long_keys ? 64 : 3, 'k');
    std::vector<Request> requests;
    requests.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        const auto delay = distribution == 0 ? count : order[index];
        requests.push_back({prefix + std::to_string(index), Clock::duration{delay}});
    }

    return requests;
}

template <Operation operation>
void Deadlines(benchmark::State& state) {
    const size_t count = state.range(0);
    const int distribution = state.range(1);
    const auto requests = MakeRequests(count, distribution, state.range(2));
    Storage storage;
    const auto duration = Clock::duration{count};

    for (auto _ : state) {
        state.PauseTiming();
        Clock::Reset();
        storage.flush();
        for (const auto& request : requests) {
            if constexpr (operation == Operation::Schedule) {
                storage.set(request.key, StringType{"value"});
            } else {
                storage.set(request.key, StringType{"value"}, request.deadline);
            }
        }

        if constexpr (operation == Operation::Expire) {
            Clock::Advance(duration * state.range(3) / 100);
        }
        state.ResumeTiming();

        if constexpr (operation == Operation::Expire) {
            storage.active_expire_cycle();
        } else {
            for (const auto& request : requests) {
                if constexpr (operation == Operation::Schedule) {
                    storage.expire(request.key, request.deadline);
                } else if constexpr (operation == Operation::Reschedule) {
                    storage.expire(request.key, duration * 2 - request.deadline + 1ms);
                } else {
                    storage.erase(request.key);
                }
            }
        }
        benchmark::DoNotOptimize(storage);
    }

    size_t remaining = count;
    std::optional<Clock::duration> next;
    if constexpr (operation == Operation::Expire) {
        remaining -= count * state.range(3) / 100;
        if (remaining) next = 1ms;
    } else if constexpr (operation == Operation::Cancel) {
        remaining = 0;
    } else if constexpr (operation == Operation::Reschedule) {
        next = duration + 1ms;
    } else {
        next = distribution == 0 ? duration : 1ms;
    }

    if (storage.size() != remaining || storage.time_until_next_expiry() != next) {
        state.SkipWithError("Incorrect live key count or next deadline");
        return;
    }

    if constexpr (operation == Operation::Expire) {
        state.SetItemsProcessed(state.iterations() * count * state.range(3) / 100);
    } else {
        state.SetItemsProcessed(state.iterations() * count);
    }
}

void ExpireCycle(benchmark::State& state) {
    constexpr int kPoolSize = 10000;
    const auto requests = MakeRequests(kPoolSize, 0, false);
    const int percentage = static_cast<int>(state.range(0));
    const int expired = kPoolSize * percentage / 100;
    Storage storage;
    for (auto _ : state) {
        state.PauseTiming();
        storage.flush();
        Clock::Reset();
        for (int index = 0; index < kPoolSize; ++index) {
            const auto deadline = index < expired ? std::chrono::milliseconds{1} : std::chrono::milliseconds{2};
            storage.set(requests[index].key, StringType{std::string(16, 'x')}, deadline);
        }
        Clock::Advance(std::chrono::milliseconds{1});
        state.ResumeTiming();

        storage.active_expire_cycle();
        benchmark::DoNotOptimize(storage);
    }

    if (storage.size() != static_cast<size_t>(kPoolSize - expired)) {
        state.SkipWithError("Incorrect number of live keys");
    }
    state.SetLabel(std::to_string(percentage) + "% expired");
}
BENCHMARK(ExpireCycle)->Arg(0)->Arg(50)->Arg(100)->Iterations(50);

constexpr auto kDeadlineCases = [](auto* benchmark) {
    benchmark->Args({1024, 1, 0})->Args({10000, 0, 0})->Args({10000, 1, 0})
        ->Args({10000, 2, 0})->Args({10000, 2, 1});
};

BENCHMARK_TEMPLATE(Deadlines, Operation::Schedule)->Apply(kDeadlineCases)->Iterations(5);
BENCHMARK_TEMPLATE(Deadlines, Operation::Reschedule)->Apply(kDeadlineCases)->Iterations(5);
BENCHMARK_TEMPLATE(Deadlines, Operation::Cancel)->Apply(kDeadlineCases)->Iterations(5);
BENCHMARK_TEMPLATE(Deadlines, Operation::Expire)->Args({10000, 0, 0, 100})
    ->Args({10000, 1, 0, 100})->Args({10000, 2, 0, 1})->Args({10000, 2, 0, 50})
    ->Args({10000, 2, 0, 100})->Args({10000, 2, 1, 100})
    ->Args({1024, 2, 0, 100})->Iterations(5);

} // namespace
