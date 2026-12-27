import argparse
from pathlib import Path

from reports import read_medians


def main():
    parser = argparse.ArgumentParser(description="Compare Google Benchmark JSON reports")
    parser.add_argument("baseline", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("--metric", choices=["cpu_time", "real_time"], default="cpu_time")
    arguments = parser.parse_args()

    try:
        baseline = read_medians(arguments.baseline, arguments.metric)
        current = read_medians(arguments.current, arguments.metric)
    except (OSError, KeyError, ValueError, TypeError) as error:
        parser.error(str(error))

    difference = baseline.keys() ^ current.keys()
    if difference:
        parser.error("unmatched cases: " + ", ".join(sorted(difference)))

    print(f"{'case':42} {'base ns':>12} {'current ns':>12} {'change':>9}")
    for name, before in baseline.items():
        after = current[name]
        print(f"{name:42} {before:12.2f} {after:12.2f} {after / before - 1:+9.2%}")


if __name__ == "__main__":
    main()
