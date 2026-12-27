"""Check CLI output for file and pipe input without timing the executable."""

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from cli_bench import ROOT, workload


def execute(binary, data, source):
    if source == "pipe":
        return subprocess.check_output([binary], input=data, timeout=60)

    with tempfile.TemporaryFile() as stream:
        stream.write(data)
        stream.seek(0)
        return subprocess.check_output([binary], stdin=stream, timeout=60)


def verify(binary):
    passed = 0
    for scale, report in ((1, "refactor.json"), (10, "refactor-scale10.json")):
        path = ROOT / "benchmarks" / "results" / report
        cases = json.loads(path.read_text(encoding="utf-8"))["cases"]
        for group in range(1, 13):
            name, data = workload(group, scale, 1)
            expected = cases[name]
            if hashlib.sha256(data).hexdigest() != expected["input_sha256"]:
                raise ValueError(f"{name} x{scale}: input differs from {report}")

            for ending, newline in (("LF", b"\n"), ("CRLF", b"\r\n")):
                payload = data.replace(b"\n", newline)
                for source in ("file", "pipe"):
                    context = f"{name} x{scale} {ending} {source}"
                    try:
                        reply = execute(binary, payload, source)
                    except subprocess.SubprocessError as error:
                        raise ValueError(f"{context}: {error}") from error

                    if sys.platform == "win32":
                        reply = reply.replace(b"\r\n", b"\n")
                    digest = hashlib.sha256(reply).hexdigest()
                    if digest != expected["output_sha256"]:
                        raise ValueError(f"{context}: unexpected output SHA-256 {digest}")
                    passed += 1
    print(f"{binary}: {passed} CLI checks passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    try:
        verify(parser.parse_args().binary.resolve())
    except (OSError, ValueError) as error:
        sys.exit(str(error))
