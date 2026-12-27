"""Publish LLVM and Google Benchmark results in the GitHub Actions summary."""

import json
import math
import os
import re
import sys
from pathlib import Path
from statistics import geometric_mean

from micro.reports import SERIES, read_samples, summarize


COVERAGE_DROP_POINTS = 0.5
SLOWDOWN_PERCENT = 15
REPETITIONS = 5
VISIBLE_REGRESSIONS = 5


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def heading(title, baseline, warnings, output):
    revision = os.environ["REVISION"]
    repository = f"{os.environ['GITHUB_SERVER_URL']}/{os.environ['GITHUB_REPOSITORY']}"
    links = f"[`{revision[:7]}`]({repository}/commit/{revision})"
    status = "📊 Current results"

    if baseline:
        base = (baseline / "revision").read_text().strip()
        links += f" vs. [`{base[:7]}`]({repository}/commit/{base})"
        links += f" · [View changes]({repository}/compare/{base}...{revision})"
        status = "⚠️ Review changes" if warnings else "✅ No regressions"

    print(f"### {title} · {status}\n\n{links}\n", file=output)


def coverage(directory, baseline, output):
    def totals(path):
        return read_json(path / "combined/coverage.json")["data"][0]["totals"]

    current = totals(directory)
    previous = totals(baseline) if baseline else {}
    rows = []
    warnings = False
    for name in ("lines", "branches", "functions", "regions"):
        percent = current[name]["percent"]
        delta = "—"
        if baseline:
            change = percent - previous[name]["percent"]
            delta = f"{change:+.2f} pp" if round(change, 2) else "0.00 pp"
            if change <= -COVERAGE_DROP_POINTS:
                warnings = True
                delta = f"⚠️ **{delta}**"
                print(f"::warning title=Coverage drop::{name.capitalize()} fell by {-change:.2f} pp")

        rows.append(f"| {name.capitalize()} | **{percent:.2f}%** | {delta} |")

    heading("Coverage", baseline, warnings, output)
    print("| Metric | Coverage | Change |", file=output)
    print("|---|---:|---:|", *rows, sep="\n", file=output)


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


def speed_change(ratio):
    change = round((ratio - 1) * 100, 1)
    return f"{change:+.1f}%" if change else "0.0%"


def benchmarks(directory, baseline, output):
    current = microbenchmarks(directory)
    expected = read_json(Path(f"benchmarks/results/history/{SERIES}.json"))["cases"]
    difference = current.keys() ^ expected.keys()
    if difference:
        raise ValueError(f"Unexpected benchmark set: {sorted(difference)}")

    suites = [
        ("CLI", cli_timings, "cli.json", cli_timings(directory)),
        ("Google Benchmark", microbenchmarks, "micro", current),
    ]
    if not baseline:
        heading("Performance", baseline, False, output)
        print("| Suite | Cases measured |", file=output)
        print("|---|---:|", file=output)
        for title, _, _, samples in suites:
            print(f"| {title} | **{len(samples)}** |", file=output)
        print("\n_No compatible baseline. See the artifacts for timings._", file=output)
        return

    rows = []
    regressions = []
    missing = False
    for title, reader, filename, samples in suites:
        previous = reader(baseline)
        ratios = {name: previous[name]["median"] / samples[name]["median"]
                  for name in samples.keys() & previous.keys()}
        if not ratios:
            missing = True
            rows.append(f"| {title} | — | No matching cases |")
            continue

        confirmed = set()
        if (directory / "first" / filename).exists():
            candidates = slowdowns(reader(directory / "first"), reader(baseline / "first"))
            confirmed = candidates & slowdowns(samples, previous)

        if confirmed:
            print(f"::warning title={title}::Possible regressions: {len(confirmed)}. See the job summary.")
            regressions.extend((ratios[name], name) for name in confirmed)

        speed = speed_change(geometric_mean(ratios.values()))
        status = f"⚠️ **{len(confirmed)}**" if confirmed else "None"
        rows.append(f"| {title} | **{speed}** | {status} |")

    heading("Performance", baseline, bool(regressions) or missing, output)
    print("| Suite | Speed vs. baseline | Regressions |", file=output)
    print("|---|---:|:---:|", *rows, sep="\n", file=output)
    if regressions:
        print("\n**Slower in both passes**\n", file=output)
        for index, (ratio, name) in enumerate(sorted(regressions)):
            if index == VISIBLE_REGRESSIONS:
                print(f"\n<details><summary>{len(regressions) - index} more</summary>\n", file=output)
            print(f"- `{name}` **{speed_change(ratio)}**", file=output)
        if len(regressions) > VISIBLE_REGRESSIONS:
            print("\n</details>", file=output)


if __name__ == "__main__":
    mode = sys.argv[1]
    directory = Path("build") / mode / "reports"
    reference = directory / "baseline"
    if "--plan" in sys.argv:
        plan_rechecks(directory, reference)
        sys.exit(0)

    revision = os.environ["REVISION"]
    summary = os.environ["GITHUB_STEP_SUMMARY"] if revision == os.getenv("GITHUB_SHA", revision) else os.devnull
    with open(summary, "a", encoding="utf-8") as output:
        report = {"coverage": coverage, "benchmarks": benchmarks}[mode]
        report(directory, reference if reference.exists() else None, output)
