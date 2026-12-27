<div align="center">

# ValStore benchmarks

[GitHub Actions](#github-actions) · [Microbenchmarks](#microbenchmarks) · [Compare revisions](#compare-revisions) · [CLI workloads](#cli-workloads) · [Server sessions](#server-sessions)

</div>

Run the examples from the repository root with CMake 3.24 or newer and a C++23 compiler. The paths assume a single-configuration build on Linux or macOS. The optional scripts use Python 3.10 or newer and its standard library.

| Question | Tool | Measurement |
|---|---|---|
| Which operation changed? | Google Benchmark via CTest | CPU time per iteration |
| How long does a command stream take? | CLI workload driver | Elapsed time per process |
| How does concurrency affect clients? | Session driver | Requests per second and latency percentiles |

## GitHub Actions

Benchmark runs start manually. To compare against a published release, enter its tag as the baseline.

1. Open [Benchmarks](https://github.com/grigoriykirillov/ValStore/actions/workflows/benchmarks.yml) in GitHub Actions.
2. Select **Run workflow** and choose the branch to measure.
3. Enter a baseline branch, tag, or commit SHA, or leave the field empty to use the default.
4. Select **Run workflow** to start the comparison.

| Run | Automatic baseline |
|---|---|
| Manual run on `main` | Previous commit |
| Manual run on another branch | Current tip of `main` |

Both builds run on the same Ubuntu runner. The summary links to the commits and highlights repeatable slowdowns. Without a compatible automatic baseline, the workflow measures the selected revision alone.

Download the raw reports from the run’s Artifacts section within 14 days.

## Microbenchmarks

```bash
cmake --preset benchmarks
cmake --build --preset benchmarks --parallel 4
ctest --preset benchmarks
```

CMake looks for Google Benchmark 1.10 and downloads the source if needed. For an offline build, add `-DFETCHCONTENT_SOURCE_DIR_BENCHMARK=/path/to/benchmark` to the configure command.

CTest runs nine executables sequentially with five repetitions per case. It saves raw JSON reports in `build/benchmarks/reports/micro/`. No Python installation is required.

| Group | Cases | Scope |
|---|---:|---|
| `storage` | 33 | Key access and collection updates |
| `ttl` | 25 | Scheduling, rescheduling, cancellation, and expiration |
| `growth` | 26 | Collection growth, memory limits, and intersections |
| `set` | 41 | Membership, mutation, and set algebra |
| `list` | 16 | Range reads and edits |
| `geo` | 35 | QuadTree construction, updates, and radius queries |
| `parser` | 39 | Lexing, conversion, dispatch, execution, and formatting |
| `lookup` | 8 | Individual stages of a long-key `GET` |
| `hashmap` | 39 | Insertion, lookup, deletion, iteration, and replacement |
| Total | 262 | [Expected cases](results/history/micro-v2.json) |

Run one group with `ctest --preset benchmarks -R '^benchmark[.]geo$'`. To validate registrations and JSON without collecting representative timings, run `python3 benchmarks/run.py --check`.

### Reading case names

Setup, key generation, and restoring collections generally happen outside the timed section. Insertion benchmarks include the cost of filling an empty structure. The key and shuffle generators use seed 42 for storage and hash maps, and 2026 for Geo and TTL. Standard libraries may produce different sequences.

<details>
<summary>Hash maps, storage, and expiration</summary>

#### Hash maps

Names encode the operation, key distribution, and entry count. `Integer` and `Stride` use steps of 1 and 16. `Random` uses 64-bit keys and `Short` uses strings such as `key:123`.

The last argument enables reservation for `Insert` or sets the hit percentage for `Find`. `Mixed` replaces every fourth key and looks up the rest. An iteration covers a full pass. Throughput counts erasing and inserting as separate operations.

#### Storage

`Set` takes the value size in bytes and a switch for a 60-second lifetime. `Get/Hit` and `Exists` visit 10,000 shuffled keys. `Mixed` takes the write percentage. `RemoveMembers` and `PopFront` time 32 operations with a given initial size and memory-limit flag. `Erase` removes every key.

#### Expiration

`ExpireCycle` uses a controlled clock and 10,000 keys with 0%, 50%, or 100% due. `Deadlines` takes the key count, deadline distribution, and prefix flag. Distribution codes 0, 1, and 2 select identical, increasing, or shuffled deadlines. Prefixes use 3 or 64 characters. `Expire` adds the percentage due.

</details>

<details>
<summary>Lists, sets, and growth</summary>

#### Growth

`Grow` runs 32 single-value commands. Its arguments specify the initial size, memory limit flag, and expected rejection. `Intersect` measures one command given two set sizes and the overlap count.

#### Sets

`Algebra` takes the first and subsequent set sizes, key count, overlap percentage relative to the smallest set, and string length. `ReadSet` measures enumeration and membership. `Remove` times 32 successful removals.

`MoveMember` times a round trip, so divide by two for a single move. `MixedInsert` adds five strings, two new, to a set of 4,096 members.

#### Lists

`ReadRange` measures one range query. `EditList` performs 16 independent insertions, replacements, or pops. Edits target the middle of the list and each pop drains the list.

</details>

<details>
<summary>Geospatial queries, parsing, and long keys</summary>

#### Geo

Searches check names, distances, and ordering against a full scan before timing. The first two arguments give the point count and distribution. Use 0 for global points or 1 for a cluster.

| Case or counter | Meaning |
|---|---|
| `Search` | Adds a radius in metres and a result limit. A limit of 0 returns every match. |
| `MoveCoincident` | Takes only the number of points at the same coordinates. |
| `candidates` | Counts distance calculations. |
| `bytes` | Estimates index memory using ValStore’s accounting rules. |

#### Parser

Cases isolate tokenization, type conversion, dispatch, command execution, and reply formatting. `ScanToken` scans arguments up to 4,096 bytes. `ReadKey` executes a full `GET`.

#### Lookup

Each iteration processes one of 4,096 or 40,960 keys sharing a prefix. `HashKey`, `FindKey`, `ParseGet`, and `ExecuteGet` isolate hashing, table lookup, parsing, and execution without formatting or file I/O.

</details>

## Compare revisions

Build the [microbenchmarks](#microbenchmarks) first. Keep the machine, compiler, build flags, and inputs fixed. Use a new output directory for each run.

```bash
python3 benchmarks/run.py --output build/results/before
```

After changing the code, rebuild and measure again.

```bash
cmake --build --preset benchmarks --parallel 4
python3 benchmarks/run.py --output build/results/after
python3 benchmarks/micro/compare.py build/results/before/summary.json build/results/after/summary.json
```

> [!NOTE]
> The local comparison reports changes in time, so a positive value means slower execution. The CI summary reports changes in speed, so a positive value means faster execution.

Each `summary.json` stores CPU time in nanoseconds per iteration, including the median and both quartiles. The raw reports retain every repetition. Pass `--metric real_time` when comparing two raw reports by elapsed time.

For a narrower comparison, use the same options on both revisions.

```bash
python3 benchmarks/run.py --groups set storage --repetitions 7 --seconds 0.04 --output build/results/collections
```

The default target is 0.02 seconds per adaptive run, with five repetitions per case. Fixed-iteration cases retain their specified counts. Use `--bin-dir` to select a different binary directory.

<details>
<summary>Compare scalar and SIMD lexer builds</summary>

```bash
for mode in OFF ON; do
    cmake --preset benchmarks -B "build/parser-$mode" -DVALSTORE_ENABLE_SIMD="$mode"
    cmake --build "build/parser-$mode" --target parser_bench --parallel 4
    "./build/parser-$mode/benchmarks/parser_bench" \
        --benchmark_filter='^(Tokenize|ScanToken|ReadKey|Execute/Exists)' \
        --benchmark_min_time=0.012s --benchmark_repetitions=8 \
        --benchmark_out="build/parser-$mode.json" --benchmark_out_format=json
done
python3 benchmarks/micro/compare.py build/parser-OFF.json build/parser-ON.json
```

</details>

## CLI workloads

Build the Release executable and verify its replies before measuring it.

```bash
cmake --preset release
cmake --build --preset release --parallel 4
python3 benchmarks/cli/verify.py build/release/bin/valstore
python3 benchmarks/cli/cli_bench.py --scale 10 --runs 5 --save build/release/base.json
```

The verifier checks 12 workloads at two scales through files and pipes with LF and CRLF input. It compares all 96 outputs, including prompts, against the saved [original](results/refactor.json) and [scaled](results/refactor-scale10.json) digests. On Windows, it normalizes CRLF in replies to LF.

After rebuilding, repeat the same workloads against the saved baseline.

```bash
python3 benchmarks/cli/cli_bench.py --scale 10 --runs 5 \
    --baseline build/release/base.json --save build/release/current.json
```

The timer includes startup, input, execution, output, and shutdown. It excludes workload generation and reply verification. The driver warms up once before each series and rejects inconsistent replies, mismatched inputs, process errors, and timeouts.

| Option | Purpose |
|---|---|
| `--cases 7 9 10 11` | Select sets, Geo, Geo search, and mixed workloads |
| `--scale N` | Increase the working set using the 11 input templates |
| `--repeat N` | Repeat a workload in one process with `FLUSHDB` between copies |
| `--runs N` | Set the number of timed processes after warm-up, default 3 |
| `--timeout N` | Set the per-process timeout in seconds, default 120 |
| `--binary PATH` | Use an executable outside `build/release/bin/` |

Workload 12 is synthetic. It operates on 4,096 distinct keys per scale unit with a shared prefix and equal byte sums. Actual hash collisions depend on the implementation.

### Interpreting results

| Metric | Meaning |
|---|---|
| `avg ms`, `median_ms` | Mean and median elapsed time in milliseconds |
| `speedup` | Baseline mean divided by current mean. Values above 1 indicate faster execution. |
| `Norm` | Faster mean divided by the evaluated mean for one workload |
| `Best`, `Harmean` | Equally weighted arithmetic and harmonic means of the normalized scores |

These scores compare two local builds. For a series of changes, keep the same baseline and track `speedup`. GitHub Actions uses medians and a [second pass for potential regressions](../docs/testing.md#performance-comparisons).

## Server sessions

> [!IMPORTANT]
> Run TCP benchmarks on a trusted network. The driver connects over loopback, but the server listens on all IPv4 interfaces.

The OS assigns a free port at startup. The driver stops the server after each scenario.

```bash
cmake --preset release
cmake --build --preset release --target valstore --parallel 4
python3 benchmarks/server/bench.py --modes tcp --output build/results/tcp.json
```

The idle test checks whether a new client must wait for a worker. Active tests warm up for 200 ms and report clients served, requests per second, and p50, p95, and p99 latency in microseconds.

On Linux and macOS, compare the worker pool with the experimental polling loop using local socket pairs.

```bash
cmake --preset benchmarks
cmake --build --preset benchmarks --target session_bench --parallel 4
python3 benchmarks/server/bench.py --modes pool poll --output build/results/sessions.json
```

Use `--clients 1 8 32 128 512` to select concurrency, `--runs 3` for repetitions, and `--seconds 1` for the measurement window. Set `--idle` to the worker count. Its default is the number of logical CPUs, with a minimum of two. Allow enough file descriptors for both ends of each connection.
