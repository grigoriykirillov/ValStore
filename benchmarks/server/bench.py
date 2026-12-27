import argparse
import json
import math
import os
import platform
import selectors
import socket
import subprocess
import sys
import time
from contextlib import ExitStack, contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REQUEST = b"GET bench\n"
RESPONSE = b'"value"\n'


@contextmanager
def server(mode, count, options, report):
    with ExitStack() as resources:
        clients = []
        if mode == "tcp":
            with socket.socket() as reservation:
                reservation.bind(("127.0.0.1", 0))
                address = reservation.getsockname()
            command = [options.binary, "--port", str(address[1])]
            descriptors = ()
        else:
            peers = []
            for _ in range(count):
                client, peer = socket.socketpair()
                clients.append(resources.enter_context(client))
                peers.append(resources.enter_context(peer))
            descriptors = tuple(peer.fileno() for peer in peers)
            command = [options.helper, mode, *map(str, descriptors)]

        process = subprocess.Popen(command, stdout=subprocess.PIPE, pass_fds=descriptors)
        try:
            if mode != "tcp":
                for peer in peers:
                    peer.close()
            with selectors.DefaultSelector() as startup:
                startup.register(process.stdout, selectors.EVENT_READ)
                if not startup.select(5):
                    raise TimeoutError("Server startup timed out")
            banner = process.stdout.readline()
            if mode == "tcp":
                if not banner.startswith(b"Listening on port "):
                    raise RuntimeError(banner)
                for _ in range(count):
                    client = resources.enter_context(socket.create_connection(address, timeout=3))
                    client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    clients.append(client)
            elif banner != b"ready\n":
                raise RuntimeError(banner)

            clients[0].settimeout(3)
            clients[0].sendall(b"SET bench value\n")
            if read_line(clients[0]) != b"OK\n":
                raise RuntimeError("Failed to prepare database")
            yield clients

            for client in clients:
                client.close()
            if mode != "tcp":
                if process.wait(timeout=5) != 0:
                    raise RuntimeError("Session benchmark failed")
                peak = int(process.stdout.readline())
                report["peak_rss_kib"] = peak / 1024 if sys.platform == "darwin" else peak
        finally:
            if process.poll() is None:
                process.kill()
            process.wait()
            process.stdout.close()


def read_line(client):
    data = bytearray()
    while not data.endswith(b"\n"):
        chunk = client.recv(64)
        if not chunk:
            raise ConnectionError("Server disconnected")
        data.extend(chunk)
    return bytes(data)


def check_session(mode, options):
    with server(mode, 1, options, {}) as clients:
        client = clients[0]
        client.sendall(b"SET item first\r\nGET item\nSET item second\nGET item\nEXIT\n")
        with client.makefile("rb") as replies:
            for expected in (b"OK\n", b'"first"\n', b"OK\n", b'"second"\n', b""):
                if replies.readline() != expected:
                    raise RuntimeError(f"{mode}: unexpected response before disconnect")


def idle_probe(clients, timeout):
    probe = clients[-1]
    probe.settimeout(3)
    probe.sendall(REQUEST)
    with selectors.DefaultSelector() as selector:
        selector.register(probe, selectors.EVENT_READ)
        stalled = not selector.select(timeout)
    if stalled:
        clients[0].close()
    if read_line(probe) != RESPONSE:
        raise RuntimeError("Invalid probe response")
    return {"waited_for_release": stalled}


def measure(clients, duration):
    with selectors.DefaultSelector() as selector:
        pending = {}
        buffers = {}
        for client in clients:
            selector.register(client, selectors.EVENT_READ)
            buffers[client] = bytearray()
            pending[client] = time.perf_counter_ns()
            client.sendall(REQUEST)

        samples = []
        answered = set()
        start = time.perf_counter_ns() + 200_000_000
        end = start + int(duration * 1e9)
        while (now := time.perf_counter_ns()) < end:
            for key, _ in selector.select((end - now) / 1e9):
                client = key.fileobj
                chunk = client.recv(64)
                if not chunk:
                    raise ConnectionError("Unexpected EOF")
                buffer = buffers[client]
                buffer.extend(chunk)
                if not RESPONSE.startswith(buffer):
                    raise RuntimeError(f"Unexpected reply {buffer!r}")
                if buffer != RESPONSE:
                    continue

                now = time.perf_counter_ns()
                if now >= end:
                    break
                if pending[client] >= start:
                    samples.append(now - pending[client])
                    answered.add(client)
                buffer.clear()
                pending[client] = time.perf_counter_ns()
                client.sendall(REQUEST)

    if not samples:
        raise TimeoutError("No completed requests")
    samples.sort()
    percentiles = {
        f"p{percentile}_us": samples[math.ceil(len(samples) * percentile / 100) - 1] / 1000
        for percentile in (50, 95, 99)
    }
    return {"served": len(answered), "completed": len(samples),
            "requests_per_second": len(samples) / duration, **percentiles}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=Path, default=ROOT / "build/release/bin/valstore")
    parser.add_argument("--helper", type=Path, default=ROOT / "build/benchmarks/benchmarks/session_bench")
    parser.add_argument("--modes", nargs="+", choices=("tcp", "pool", "poll"), default=["tcp"])
    parser.add_argument("--clients", nargs="+", type=int, default=[1, 8, 32, 128, 512])
    parser.add_argument("--idle", type=int, default=max(2, os.cpu_count() or 2))
    parser.add_argument("--seconds", type=float, default=1)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--output", type=Path, default=ROOT / "build/results/server.json")
    options = parser.parse_args()
    if min(*options.clients, options.idle, options.runs) < 1 or not 0 < options.seconds < math.inf:
        parser.error("Counts and duration must be positive")

    for mode in options.modes:
        check_session(mode, options)

    results = []
    for run in range(options.runs):
        for count in [None, *options.clients]:
            for mode in options.modes[::1 if run % 2 == 0 else -1]:
                row = {"mode": mode, "run": run + 1, "clients": count or options.idle + 1}
                with server(mode, row["clients"], options, row) as clients:
                    if count is None:
                        row.update(idle_probe(clients, 0.25))
                    else:
                        row.update(measure(clients, options.seconds))
                print(json.dumps(row), flush=True)
                results.append(row)

    options.output.parent.mkdir(exist_ok=True, parents=True)
    options.output.write_text(json.dumps({
        "platform": platform.platform(), "seconds": options.seconds, "idle": options.idle,
        "results": results,
    }, indent=2) + "\n")


if __name__ == "__main__":
    main()
