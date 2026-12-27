"""Run and validate ValStore microbenchmarks one group at a time."""

import argparse
import json
import math
import platform
import subprocess
import tempfile
from datetime import datetime, timezone
from pathlib import Path

from micro.reports import SERIES, read_medians, read_samples, summarize


ROOT = Path(__file__).resolve().parents[1]
GROUPS = ("storage", "ttl", "growth", "set", "list", "geo", "parser", "lookup", "hashmap")


def run_group(binary, report, repetitions, minimum):
    listing = subprocess.check_output([binary, "--benchmark_list_tests=true"], text=True)
    names = listing.splitlines()
    if not names or len(names) != len(set(names)):
        raise ValueError(f"{binary}: empty or duplicate registrations")

    command = [binary, f"--benchmark_min_time={minimum}", f"--benchmark_repetitions={repetitions}",
               "--benchmark_out_format=json", f"--benchmark_out={report}"]
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)

    samples = read_samples(json.loads(report.read_text(encoding="utf-8")), "cpu_time", check_only=minimum == "1x")
    if set(names) != samples.keys():
        raise ValueError(f"{binary}: unmatched cases: {sorted(set(names) ^ samples.keys())}")
    for name, values in samples.items():
        if len(values) != repetitions:
            raise ValueError(f"{name}: expected {repetitions} samples, got {len(values)}")

    return samples


def run(arguments, directory):
    repetitions = 1 if arguments.check else arguments.repetitions
    minimum = "1x" if arguments.check else f"{arguments.seconds}s"
    results = {}
    for group in arguments.groups:
        binary = arguments.bin_dir / f"{group}_bench"
        samples = run_group(binary, directory / f"{group}.json", repetitions, minimum)
        results.update({f"{group}/{name}": values for name, values in samples.items()})
        print(f"{group}: {len(samples)} cases", flush=True)

    if arguments.check:
        baseline = ROOT / "benchmarks/results/history" / f"{SERIES}.json"
        names = read_medians(baseline, "cpu_time")
        expected = set(names)
        if set(arguments.groups) != set(GROUPS):
            expected = {name for name in names if name.partition("/")[0] in arguments.groups}
        difference = expected ^ results.keys()
        if difference:
            raise ValueError(f"{SERIES}: unmatched cases: {sorted(difference)}")
        print(f"Checked {len(results)} cases")
        return

    print(f"Validated {len(results)} cases, {repetitions} run(s) each")

    summary = {
        "series": SERIES,
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "platform": platform.platform(),
        "machine": platform.machine(),
        "metric": "cpu_time",
        "unit": "ns",
        "minimum": minimum,
        "repetitions": repetitions,
        "cases": {name: summarize(values) for name, values in sorted(results.items())},
    }
    (directory / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin-dir", type=Path, default=ROOT / "build/benchmarks/benchmarks")
    parser.add_argument("--groups", nargs="+", choices=GROUPS, default=GROUPS)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="validate all cases without saving timings")
    mode.add_argument("--output", type=Path, help="new directory for raw reports and summary")
    parser.add_argument("--seconds", type=float, default=0.02)
    parser.add_argument("--repetitions", type=int, default=5)
    arguments = parser.parse_args()
    if arguments.repetitions < 3 or not math.isfinite(arguments.seconds) or arguments.seconds <= 0:
        parser.error("expected at least three repetitions and a positive duration")
    if len(set(arguments.groups)) != len(arguments.groups):
        parser.error("duplicate benchmark group")

    try:
        if arguments.check:
            with tempfile.TemporaryDirectory() as directory:
                run(arguments, Path(directory))
        else:
            arguments.output.mkdir(parents=True)
            run(arguments, arguments.output)
    except (OSError, KeyError, ValueError, TypeError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
