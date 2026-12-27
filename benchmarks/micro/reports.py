"""Read Google Benchmark repetitions and ValStore summaries."""

import json
import math
from collections import defaultdict
from statistics import median, quantiles


SERIES = "micro-v2"
NANOSECONDS = {"ns": 1, "us": 1_000, "ms": 1_000_000, "s": 1_000_000_000}


def read_samples(report, metric, *, check_only=False):
    if not isinstance(report["context"], dict):
        raise ValueError("missing benchmark environment")

    samples = defaultdict(dict)
    expected = {}
    for row in report["benchmarks"]:
        name = row["name"]
        if row.get("error_occurred") or row.get("skipped"):
            raise ValueError(f"{name} did not complete")
        if row.get("run_type") == "aggregate":
            continue

        repetitions = row["repetitions"]
        if expected.setdefault(name, repetitions) != repetitions:
            raise ValueError(f"{name}: inconsistent repetition count")
        index = row["repetition_index"]
        if index in samples[name] or not 0 <= index < repetitions:
            raise ValueError(f"{name}: invalid repetition {index}")
        if row["iterations"] < 1 or row["threads"] != 1:
            raise ValueError(f"{name}: invalid iteration or thread count")

        time = row[metric] * NANOSECONDS[row["time_unit"]]
        if not math.isfinite(time) or time < 0 or (not check_only and time == 0):
            raise ValueError(f"{name}: invalid timing")
        samples[name][index] = time

    if not samples:
        raise ValueError("no individual measurements")

    for name, values in samples.items():
        if len(values) != expected[name]:
            raise ValueError(f"{name}: expected {expected[name]} samples, got {len(values)}")

    return {name: list(values.values()) for name, values in samples.items()}


def summarize(samples):
    lower, middle, upper = quantiles(samples, n=4, method="inclusive")
    return {"median": middle, "q1": lower, "q3": upper}


def read_medians(path, metric):
    report = json.loads(path.read_text(encoding="utf-8"))
    if "cases" not in report:
        samples = read_samples(report, metric)
        return {name: median(values) for name, values in samples.items()}

    if (report["series"], report["metric"], report["unit"]) != (SERIES, metric, "ns"):
        raise ValueError(f"{path}: incompatible summary")
    if not report["cases"]:
        raise ValueError(f"{path}: empty summary")

    medians = {}
    for name, case in report["cases"].items():
        if not 0 < case["q1"] <= case["median"] <= case["q3"] < math.inf:
            raise ValueError(f"{path}: invalid quartiles for {name}")
        medians[name] = case["median"]

    return medians
