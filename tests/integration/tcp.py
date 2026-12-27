"""Exercise the listening socket, session boundaries and idle timeout over TCP."""

import socket
import subprocess
import sys


def expect(client, request, response):
    client.sendall(request)
    with client.makefile("rb") as stream:
        actual = stream.read()
    if actual != response:
        raise RuntimeError(f"Expected {response!r}, received {actual!r}")


def check(binary):
    command = [binary, "--port", "0", "--timeout", "1"]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as server:
        try:
            banner = server.stdout.readline().strip()
            if not banner.startswith(b"Listening on port "):
                raise RuntimeError(f"Unexpected server startup: {banner!r}")

            port = int(banner.removeprefix(b"Listening on port "))
            if not 0 < port <= 65535:
                raise RuntimeError(f"Invalid assigned port: {port}")

            address = ("127.0.0.1", port)
            with socket.create_connection(address, timeout=5) as first:
                expect(first, b"SET item first\r\nGET item\nEXIT\n", b'OK\n"first"\n')

            with socket.create_connection(address, timeout=5) as second:
                expect(second, b"GET item\nEXIT\n", b'"first"\n')

            with socket.create_connection(address, timeout=5) as idle:
                if idle.recv(1):
                    raise RuntimeError("Unexpected data on idle connection")
        finally:
            server.terminate()


if __name__ == "__main__":
    check(sys.argv[1])
