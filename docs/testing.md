<div align="center">

# Build and test ValStore

[Console and TCP server](#console-and-tcp-server) · [Run tests](#run-tests) · [Build presets](#build-presets) · [Code style](#code-formatting-and-linting) · [Coverage](#coverage) · [TCP checks](#tcp-checks) · [CI](#continuous-integration) · [Releases](#release-checks)

</div>

The examples use CMake 3.24 or newer, a C++23 compiler, and a single-configuration generator such as Ninja or Make on Linux or macOS. Run the commands from the repository root.

## Console and TCP server

```bash
cmake --preset release
cmake --build --preset release --parallel 4
./build/release/bin/valstore
```

The console accepts [one command per line](commands.md). Enter `EXIT` to close it. Starting a new process creates an empty database.

For a shared database, start the TCP server on a trusted network. It listens on all IPv4 interfaces. The following example sets a 64 MiB limit and a 60-second socket timeout.

```bash
./build/release/bin/valstore --port 6379 --maxmemory 64mb --timeout 60
```

Use `--port 0` to let the OS choose a port. The server prints the port at startup. The default read and write timeout is 300 seconds. A timeout of `0` disables it.

## Run tests

The CLI verifier and the optional TCP test require Python 3.10 or newer.

```bash
cmake --preset tests
cmake --build --preset tests --parallel 4
ctest --preset tests --parallel 4
python3 benchmarks/cli/verify.py build/tests/bin/valstore
```

CMake looks for GoogleTest with GoogleMock and downloads GoogleTest 1.16.0 through FetchContent if needed. For an offline build, add `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/googletest` to the configure command.

| Suite | What it checks |
|---|---|
| [Unit](../tests/unit) | Individual components, including expiration with a controlled clock, hash table behavior against a reference container, and spatial queries against a full scan |
| [Integration](../tests/integration) | Public commands, state transitions, CLI arguments, and client sessions |
| [CLI](../benchmarks/cli/verify.py) | Exact output across 12 workloads, two scales, two input sources, and two line endings |
| [Consumer](../tests/consumer) | A separate CMake project linking against `valstore::core` via FetchContent |

<details>
<summary>Filter tests or diagnose order-dependent failures</summary>

Use a regular expression to select individual CTest cases.

```bash
ctest --preset tests -R 'Members4096|DeadlineOverflow|UnknownOrigin' --no-tests=error
```

Run each GoogleTest binary directly to shuffle cases within one process. Keep the same seed to reproduce the sequence.

```bash
build/tests/tests/valstore_unit_tests --gtest_shuffle --gtest_repeat=10 --gtest_random_seed=2026
build/tests/tests/valstore_integration_tests --gtest_shuffle --gtest_repeat=10 --gtest_random_seed=2026
```

</details>

## Build presets

Each configure preset uses its own `build/<preset>` directory. Run `cmake --list-presets=all` to see the configure, build, and test presets.

| Preset | Configuration |
|---|---|
| `release`, `debug` | Library and CLI without test dependencies |
| `tests`, `tests-release` | GoogleTest in Debug or Release mode |
| `tests-scalar` | Debug tests with lexer SIMD disabled |
| `asan-ubsan` | AddressSanitizer and UndefinedBehaviorSanitizer |
| `tsan` | ThreadSanitizer |
| `coverage` | Clang instrumentation and LLVM coverage reports |
| `benchmarks` | Release CLI and [Google Benchmark suites](../benchmarks/README.md) |

### AddressSanitizer and UndefinedBehaviorSanitizer

```bash
cmake --preset asan-ubsan
cmake --build --preset asan-ubsan --parallel 4
ctest --preset asan-ubsan
```

## Code formatting and linting

`clang-format` applies the repository’s C++ layout rules. This command prints the formatted file without modifying it.

```bash
clang-format --style=file apps/main.cpp
```

`clang-tidy` checks naming, dangling handles, and use after move. The `lint` preset below checks the application and library using the coverage build’s compilation database.

## Coverage

Use matching versions of Clang, `llvm-profdata`, and `llvm-cov`. The lint target also needs `clang-tidy` and `run-clang-tidy` on your path.

```bash
cmake --preset coverage
cmake --build --preset coverage --parallel 4
cmake --build --preset lint
```

Open `build/coverage/reports/combined/html/index.html` for a line-by-line view. Each report directory also contains `coverage.txt` and `coverage.json`.

| Report | Inputs |
|---|---|
| `unit` | Unit test profile |
| `integration` | Integration test profile |
| `combined` | Both test profiles and the CLI `--help` profile, merged before computing percentages |

[Coverage.cmake](../cmake/Coverage.cmake) enables instrumentation and builds a shared coverage map. [ReportCoverage.cmake](../cmake/ReportCoverage.cmake) runs each suite once, merges counters with `llvm-profdata`, and generates reports with `llvm-cov`.

Coverage includes `src`, `include`, and `apps`. It excludes dependencies, test code, live TCP checks, the 96 external CLI checks, and benchmarks.

## TCP checks

POSIX session tests use local socket pairs to exercise fragmented input, CRLF, large replies, and idle timeouts. Enable the loopback test to check real connections, reply ordering, and reconnection.

```bash
cmake --preset tests -DVALSTORE_TEST_TCP=ON
cmake --build --preset tests --parallel 4
ctest --preset tests -R '^server\.tcp$' --no-tests=error
```

The test starts ValStore with `--port 0` and connects to the port printed by the server. The test environment must allow local sockets and port binding.

See [server benchmarks](../benchmarks/README.md#server-sessions) for throughput and latency measurements.

## Continuous integration

GitHub Actions checks the proposed merge when a pull request opens, reopens, or receives new commits. A push with multiple commits triggers one set of checks. A newer update cancels any checks still running for that pull request.

Merging a pull request does not repeat the checks. To test a branch directly, select **Actions → CI → Run workflow**.

| Runner | Compiler | Checks |
|---|---|---|
| Ubuntu | GCC | Release, consumer build, CLI, benchmark compilation |
| Ubuntu | Clang | Scalar Debug, CLI, ASan and UBSan, coverage, lint |
| macOS 15 (ARM64) | Apple Clang (Xcode 26.3) | Release, consumer build, CLI, TSan |
| Windows | MSVC | Release, consumer build, CLI |

Release builds test FetchContent against the checked-out source tree. GitHub keeps test XML and coverage reports for 14 days. CI verifies CLI output and builds the benchmarks. A separate workflow measures performance.

### Coverage comparisons

CI measures coverage for both revisions on the same runner.

| Event | Baseline |
|---|---|
| Pull request targeting `main` | Base commit of the proposed merge |
| Other pull requests and manual runs | Tip of `main` at checkout |

CI skips the comparison if the baseline is unavailable, lacks `cmake/ReportCoverage.cmake`, or matches the tested revision.

A drop of at least 0.5 percentage points in line, branch, function, or region coverage produces a warning.

### Performance comparisons

The separate [Benchmarks workflow](../.github/workflows/benchmarks.yml) runs on demand. See [running benchmarks on GitHub](../benchmarks/README.md#github-actions) for baseline selection.

The report compares median times for each matching case. CLI measures elapsed time. Google Benchmark measures CPU time.

| Column | How to read it |
|---|---|
| Speed vs. baseline | A positive value means faster execution. Each case contributes equally to the geometric mean of baseline time divided by current time. |
| Regressions | Number of workloads that crossed the slowdown threshold in both passes. |

A workload is flagged when median time rises by at least 15% and the current lower quartile exceeds the previous upper quartile in both passes.

Each pass uses five samples per workload. CI repeats affected Google Benchmark groups and the CLI suite if flagged, reversing the revision order. The summary uses the latest measurements and lists only regressions observed in both passes. Expand the list to see more than five. Raw measurements are available in the artifacts.

Warnings leave the job green. Invalid samples, a mismatch with the expected microbenchmark list, or different CLI replies fail the check.

## Release checks

Tag a commit that passed the pull request checks. Pushing a version tag such as `v1.0.0` starts the Release workflow. It checks the tag against the CMake project version, builds the CLI on each platform, and verifies the output before packaging. It does not repeat the CI matrix.

| Platform | Architecture | Archive |
|---|---|---|
| Linux | x86-64 | `.tar.gz` |
| macOS | ARM64 | `.tar.gz` |
| Windows | x86-64 | `.zip` |

The workflow creates a draft with the three archives and `SHA256SUMS`. Publishing the draft starts no additional jobs.

### Retrying a failed package build

If packaging failed, merge the workflow fix into `main`. In **Actions → Release → Run workflow**, select `main` and enter the existing tag, for example `v1.0.0`. The workflow uses the packaging instructions from `main` and builds the tagged source. This manual run verifies the CLI and creates a draft without repeating the full CI matrix. Use it only if the release has no draft yet.
