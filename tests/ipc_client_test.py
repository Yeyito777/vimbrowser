#!/usr/bin/env python3
"""Check native and fallback client framing against a private echo socket."""
import base64
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile


def check(client, args, expected):
    with tempfile.TemporaryDirectory(prefix="vb-ipc-", dir="/tmp") as temp:
        path = temp + "/s"
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(path)
            listener.listen(1)
            listener.settimeout(5)
            with subprocess.Popen([client, *args], env=dict(os.environ, VIMBROWSER_IPC=path),
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
                try:
                    conn, _ = listener.accept()
                    with conn:
                        conn.settimeout(5)
                        line = b""
                        while not line.endswith(b"\n"):
                            part = conn.recv(4096)
                            if not part:
                                break
                            line += part
                        assert line == expected, (client, len(line), line[:96])
                        conn.sendall(b"complete\n")
                    out, err = proc.communicate(timeout=5)
                    assert proc.returncode == 0 and out == b"complete\n", (out, err)
                finally:
                    if proc.poll() is None:
                        proc.kill()


def main():
    for client in sys.argv[1:]:
        check(client, [], b"status\n")
        check(client, ["key", "ctrl+j"], b"key ctrl+j\n")
        check(client, ["js", "17", "x", "=", "2"], b"js 17 x = 2\n")
        for source in ["x\ny", "\r\nx\n", " // comment\n雪 🐈", "a\n" + "." * 66000]:
            payload = base64.b64encode(source.encode()) + b"\n"
            check(client, ["js", "17", source], b"js-base64 17 " + payload)
            check(client, ["frame-js 17 node-23 " + source], b"frame-js-base64 17 node-23 " + payload)
        print("PASS", Path(client).name, "single line, JS, CRLF, UTF-8 and split read")


if __name__ == "__main__":
    main()
