#!/usr/bin/env python3
"""Single-process CLI benchmark. Uses only Python's standard library."""

import argparse
import hashlib
import json
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BINARY = ROOT / "build/release" / "bin" / "valstore"


def positive(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return number


def hash_workload(scale):
    count = 4096 * scale
    width = (count - 1).bit_length()
    keys = ["prefix_" + "x" * 64 + "".join("ab" if bit == "0" else "ba"
            for bit in format(i, f"0{width}b")) for i in range(count)]
    lines = [f"SET {key} {i}" for i, key in enumerate(keys)]
    lines.extend(f"GET {key}" for key in reversed(keys))
    lines.extend(f"DEL {key}" for key in keys[::2])
    lines.extend(f"EXISTS {key}" for key in keys)
    lines.append("DBSIZE")
    return ("\n".join(lines) + "\nEXIT\n").encode()


def scaled_line(group, line, index):
    if group <= 4:
        return re.sub(r'(?<!\S)(?=(?:p|tmp|kc|no_|s|ttl|dead|missing)\d)',
                      f"r{index}_", line)
    if group in (5, 6):
        return re.sub(r'(?<!\S)(?=li?\d+_v\d+)', f"r{index}_", line)
    if group in (7, 8):
        return re.sub(r'(?<!\S)(?=(?:m|common|only|[abc])\d)', f"r{index}_", line)
    fields = line.split()
    if fields[0] == "GEOADD":
        for i in range(4, len(fields), 3):
            fields[i] += f"_{index}"
            latitude = float(fields[i - 1])
            offset = (1 if latitude < 0 else -1) * index * 1e-7
            fields[i - 1] = f"{latitude + offset:.9f}"
    elif fields[0] in ("GEODIST", "GEOPOS"):
        count = 4 if fields[0] == "GEODIST" else len(fields)
        for i in range(2, count):
            fields[i] += f"_{index}"
    elif group == 11:
        return re.sub(r'(?<!\S)(?=(?:mxs|mxdead|mxm)\d)', f"r{index}_", line)
    return " ".join(fields)


def workload(group, scale, repeat):
    if group == 12:
        name, raw = "12-hashflood-synthetic", hash_workload(scale)
    else:
        path, = (ROOT / "tests/smoke").glob(f"{group:02d}-*.in")
        name, raw = path.stem, path.read_bytes()
    raw = raw.replace(b"\r\n", b"\n")
    if scale == repeat == 1:
        return name, raw

    lines = raw.decode().splitlines()
    if lines.pop().upper() != "EXIT":
        raise ValueError(f"{name} must end with EXIT")
    body = list(lines)
    if group != 12:
        for i in range(1, scale):
            body.extend(scaled_line(group, line, i) for line in lines)
    data = ("\n".join(body) + "\n").encode()
    return name, b"FLUSHDB\n".join([data] * repeat) + b"EXIT\n"


def measure(binary, data, runs, timeout, expected):
    samples = []
    with tempfile.TemporaryFile() as source, tempfile.TemporaryFile() as output:
        source.write(data)
        source.flush()
        for i in range(runs + 1):
            source.seek(0)
            output.seek(0)
            output.truncate()
            start = time.perf_counter_ns()
            subprocess.run([binary], stdin=source, stdout=output, check=True, timeout=timeout)
            elapsed = (time.perf_counter_ns() - start) / 1e6
            output.seek(0)
            reply = output.read()
            if sys.platform == "win32":
                reply = reply.replace(b"\r\n", b"\n")
            if not reply or b"(error)" in reply:
                raise ValueError("empty output or a command returned an error")
            digest = hashlib.sha256(reply).hexdigest()
            if expected is not None and digest != expected:
                raise ValueError("output differs from the baseline or a previous run")
            expected = digest
            if i:
                samples.append(elapsed)
    return samples, expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, help="existing executable, otherwise build Release")
    parser.add_argument("--runs", type=positive, default=3, help="timed runs after one warm-up")
    parser.add_argument("--scale", type=positive, default=1, help="grow the working set")
    parser.add_argument("--repeat", type=positive, default=1, help="repeat with FLUSHDB in one process")
    parser.add_argument("--cases", nargs="+", type=int, choices=range(1, 13), default=range(1, 13))
    parser.add_argument("--timeout", type=positive, default=120, help="seconds per process")
    parser.add_argument("--baseline", type=Path, help="compare with a saved JSON report")
    parser.add_argument("--save", type=Path, help="save a JSON report")
    args = parser.parse_args()
    if args.save and args.baseline and args.save.resolve() == args.baseline.resolve():
        parser.error("use separate paths for the baseline and the new report")

    baseline = json.loads(args.baseline.read_text()) if args.baseline else None
    if not args.binary:
        build = DEFAULT_BINARY.parents[1]
        subprocess.run(["cmake", "-S", ROOT, "-B", build, "-DCMAKE_BUILD_TYPE=Release",
                        "-DVALSTORE_BUILD_CLI=ON", "-DVALSTORE_BUILD_TESTS=OFF", "-DVALSTORE_BUILD_BENCHMARKS=OFF"], check=True)
        subprocess.run(["cmake", "--build", build, "--target", "valstore", "--parallel"], check=True)
    binary = (args.binary or DEFAULT_BINARY).resolve()
    report = {
        "utc": datetime.now(timezone.utc).isoformat(),
        "platform": platform.platform(), "machine": platform.machine(),
        "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
        "scale": args.scale, "repeat": args.repeat, "runs": args.runs, "cases": {}
    }
    if baseline and baseline["platform"] != report["platform"]:
        print("Warning: different platforms, timings may not be comparable", file=sys.stderr)
    print(f"{'case':25} {'commands':>9} {'runs (ms)':>{args.runs * 10}} {'avg ms':>10}", end="")
    print("   base ms   speedup   norm" if baseline else "")
    norms, old_norms = [], []
    for group in dict.fromkeys(args.cases):
        name, data = workload(group, args.scale, args.repeat)
        ref = baseline["cases"].get(name) if baseline else None
        fingerprint = hashlib.sha256(data).hexdigest()
        if baseline and (not ref or ref["input_sha256"] != fingerprint):
            raise ValueError(f"{name}: missing or different input in baseline (check scale/repeat)")
        try:
            samples, digest = measure(binary, data, args.runs, args.timeout,
                                      ref["output_sha256"] if ref else None)
        except (ValueError, subprocess.SubprocessError) as error:
            raise ValueError(f"{name}: {error}") from error
        average = statistics.mean(samples)
        count = data.count(b"\n") - 1
        row = {"commands": count, "input_sha256": fingerprint, "output_sha256": digest,
               "times_ms": samples, "avg_ms": average, "median_ms": statistics.median(samples)}
        report["cases"][name] = row
        values = "".join(f"{sample:10.2f}" for sample in samples)
        print(f"{name:25} {count:9} {values} {average:10.2f}", end="")
        if ref:
            old = ref["avg_ms"]
            best = min(old, average)
            norms.append(best / average)
            old_norms.append(best / old)
            row.update(speedup=old / average, norm=best / average)
            print(f" {old:9.2f} {old / average:8.2f}x {best / average:7.2%}", end="")
        print(flush=True)
    if baseline:
        report["baseline_sha256"] = baseline["binary_sha256"]
        for label, scores in [("baseline", old_norms), ("current", norms)]:
            mean = statistics.mean(scores)
            harmonic = statistics.harmonic_mean(scores)
            report[label] = {"best": mean, "harmean": harmonic}
            print(f"{label:9} local Best {mean:.2%}   Harmean {harmonic:.2%}")
    if args.save:
        args.save.parent.mkdir(parents=True, exist_ok=True)
        args.save.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
