#!/usr/bin/env python3
"""Check native and fallback client framing against a private echo socket."""
import base64
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile


def check(client, args, expected, response=b"complete\n", *, success=True):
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
                        conn.sendall(response)
                    out, err = proc.communicate(timeout=5)
                    assert proc.returncode == (0 if success else 1), (client, args[:2], err[:100])
                    if response == b"complete\n":
                        assert out == response, (out, err)
                    return out, err
                finally:
                    if proc.poll() is None:
                        proc.kill()


def screenshots(client):
    image = b"\x89PNG\r\n\x1a\n" + bytes(range(256)) * 3000
    encoded = base64.b64encode(image).decode()
    meta = {"tabid": 17, "url": 'https://example.test/雪?x=,"data":"not-an-image"',
            "mime_type": "image/png", "encoding": "base64"}
    reply = json.dumps(dict(meta, data=encoded), ensure_ascii=False,
                       separators=(",", ":")).encode() + b"\n"
    args = ["screenshot", "17"]
    wire = b"screenshot 17\n"
    assert check(client, args, wire, reply) == (image, b"")
    assert check(client, [*args, "--json"], wire, reply) == (reply, b"")
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp) / "a b" / "test.png"
        out, err = check(client, [*args, "-o", str(path)], wire, reply)
        assert not err and json.loads(out) == dict(meta, path=str(path), bytes=len(image))
        assert path.read_bytes() == image
    # Older senders can escape the data or put it before the metadata.
    assert check(client, args, wire, b'{"data": "\\/w==", "tabid":17}\n') == (b"\xff", b"")
    error = b"ERR screenshot failed or document changed\n"
    assert check(client, args, wire, error, success=False) == (b"", error)
    assert check(client, args + ["--json"], wire, error, success=False) == (error, b"")
    out, err = check(client, args, wire, b'{"tabid":17,"data":"!!"}\n', success=False)
    assert not out and b"invalid screenshot response" in err


def main():
    for client in sys.argv[1:]:
        check(client, [], b"status\n")
        check(client, ["key", "ctrl+j"], b"key ctrl+j\n")
        check(client, ["js", "17", "x", "=", "2"], b"js 17 x = 2\n")
        for source in ["x\ny", "\r\nx\n", " // comment\n雪 🐈", "a\n" + "." * 66000]:
            payload = base64.b64encode(source.encode()) + b"\n"
            check(client, ["js", "17", source], b"js-base64 17 " + payload)
            check(client, ["frame-js 17 node-23 " + source], b"frame-js-base64 17 node-23 " + payload)
        screenshots(client)
        print("PASS", Path(client).name, "framing, split reads and PNG, metadata and JSON output")


if __name__ == "__main__":
    main()
