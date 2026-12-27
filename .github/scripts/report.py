"""Publish LLVM and Google Benchmark results in the GitHub Actions summary."""

import json
import math
import os
import re
import sys
from pathlib import Path

from micro.reports import SERIES, read_samples, summarize


COVERAGE_DROP_POINTS = 0.5
SLOWDOWN_PERCENT = 15
REPETITIONS = 5


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def coverage(directory, baseline, output):
    def totals(path):
        return read_json(path / "combined/coverage.json")["data"][0]["totals"]

    current = totals(directory)
    previous = totals(baseline) if baseline else {}
    print("| Metric | Covered | Total | Base | Current | Change (pp) |", file=output)
    print("|---|---:|---:|---:|---:|---:|", file=output)
    for name in ("lines", "branches", "functions", "regions"):
        metric = current[name]
        percent = metric["percent"]
        before = delta = "—"
        if baseline:
            original = previous[name]["percent"]
            change = percent - original
            before, delta = f"{original:.2f}%", f"{change:+.2f}"
            if change <= -COVERAGE_DROP_POINTS:
                delta += " ⚠️"
                print(f"::warning title=Coverage drop::{name.capitalize()} fell by {-change:.2f} pp")

        print(f"| {name.capitalize()} | {metric['covered']} | {metric['count']} | "
              f"{before} | {percent:.2f}% | {delta} |", file=output)


def summarize_timings(samples):
    if len(samples) != REPETITIONS or any(not math.isfinite(time) or time <= 0 for time in samples):
        raise ValueError(f"Expected {REPETITIONS} positive timings")
    return summarize(samples)


def microbenchmarks(directory):
    cases = {}
    for path in sorted((directory / "micro").glob("*.json")):
        for name, samples in read_samples(read_json(path), "cpu_time").items():
            cases[f"{path.stem}/{name}"] = summarize_timings(samples)
    if not cases:
        raise ValueError("Missing Google Benchmark results")
    return cases


def cli_timings(directory):
    cases = read_json(directory / "cli.json")["cases"]
    if not cases:
        raise ValueError("Missing CLI results")
    return {name: summarize_timings(case["times_ms"]) for name, case in cases.items()}


def change_percent(sample, base):
    return (sample["median"] - base["median"]) * 100 / base["median"]


def slowdowns(current, previous):
    return {name for name, sample in current.items() if name in previous
            and change_percent(sample, previous[name]) >= SLOWDOWN_PERCENT
            and sample["q1"] > previous[name]["q3"]}


def plan_rechecks(directory, baseline):
    candidates = slowdowns(microbenchmarks(directory), microbenchmarks(baseline))
    groups = sorted({name.split("/")[0] for name in candidates})
    if any(not re.fullmatch(r"[a-z0-9_]+", group) for group in groups):
        raise ValueError("Invalid benchmark group")

    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        print("groups=" + "|".join(groups), file=output)
        if slowdowns(cli_timings(directory), cli_timings(baseline)):
            print("cli=true", file=output)


def timings(title, unit, current, previous, confirmed, output, *, limit=None, commands=None):
    rows = []
    regressions = slowdowns(current, previous) & confirmed

    for name, sample in current.items():
        before = delta = "—"
        change = 0
        if name in previous:
            base = previous[name]
            change = change_percent(sample, base)
            before, delta = f"{base['median']:.2f}", f"{change:+.1f}%"
            if name in regressions:
                delta += " ⚠️"

        count = f" {commands[name]} |" if commands else ""
        rows.append((name in regressions, change, f"| `{name}` |{count} {before} | {sample['median']:.2f} | {delta} |"))

    print(f"\n#### {title} · {len(rows)} cases", file=output)
    if previous:
        matched = len(current.keys() & previous.keys())
        print(f"Compared cases: {matched} · Possible regressions: {len(regressions)}", file=output)
        if regressions:
            print(f"::warning title={title}::Possible regressions: {len(regressions)}. See the job summary.")

    def table(entries):
        count = " Commands |" if commands else ""
        print(f"\n| Workload |{count} Base ({unit}) | Current ({unit}) | Change |", file=output)
        print("|---|" + "---:|" * (4 if commands else 3), file=output)
        for _, _, row in entries:
            print(row, file=output)

    if limit and previous:
        rows.sort(reverse=True)
    table(rows[:limit])
    if limit and len(rows) > limit:
        print("\n<details><summary>Remaining cases</summary>", file=output)
        table(rows[limit:])
        print("\n</details>", file=output)


def benchmarks(directory, baseline, output):
    current = microbenchmarks(directory)
    expected = read_json(Path(f"benchmarks/results/history/{SERIES}.json"))["cases"]
    difference = current.keys() ^ expected.keys()
    if difference:
        raise ValueError(f"Unexpected benchmark set: {sorted(difference)}")

    def first_pass(reader, filename):
        if not baseline or not (directory / "first" / filename).exists():
            return set()
        return slowdowns(reader(directory / "first"), reader(baseline / "first"))

    print(f"Median of {REPETITIONS} runs. Lower is faster. ⚠️ Slowdown ≥ {SLOWDOWN_PERCENT}% "
          "with non-overlapping interquartile ranges in both passes.", file=output)
    workloads = read_json(directory / "cli.json")["cases"]
    timings("CLI", "ms", cli_timings(directory), cli_timings(baseline) if baseline else {},
            first_pass(cli_timings, "cli.json"), output,
            commands={name: case["commands"] for name, case in workloads.items()})
    timings("Google Benchmark", "CPU ns", current, microbenchmarks(baseline) if baseline else {},
            first_pass(microbenchmarks, "micro"), output, limit=10)


if __name__ == "__main__":
    mode = sys.argv[1]
    directory = Path("build") / mode / "reports"
    reference = directory / "baseline"
    if "--plan" in sys.argv:
        plan_rechecks(directory, reference)
        sys.exit(0)

    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as output:
        print(f"### {mode.capitalize()} · `{os.environ['REVISION'][:7]}`\n", file=output)
        if reference.exists():
            print(f"Base commit `{(reference / 'revision').read_text().strip()[:7]}`\n", file=output)
        else:
            print("No compatible parent report. Showing current results only.\n", file=output)
        report = {"coverage": coverage, "benchmarks": benchmarks}[mode]
        report(directory, reference if reference.exists() else None, output)
