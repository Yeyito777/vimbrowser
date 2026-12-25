#!/usr/bin/env python3
"""Optimized WebAssembly code reaches the code cache on disk.

V8 waits until no function was optimized for two seconds. Four functions
which get hot one after another have it wait once more than the first does.
"""

from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
import threading

from engine_harness import launch, until

FUNCTIONS = 4
PAGE = b"""<!doctype html><script>
(async () => {
  const module = await WebAssembly.compileStreaming(fetch('/m.wasm'));
  window.kept = new WebAssembly.Instance(module);
  for (let round = 0; round < 40; round++) {
    for (const f of Object.values(kept.exports)) f(40000);
    await new Promise(resolve => setTimeout(resolve));
  }
  window.done = true;
})();
</script>"""


def leb(value):
    out = b""
    while value > 127:
        out, value = out + bytes([value & 127 | 128]), value >> 7
    return out + bytes([value])


def section(number, *entries):
    body = leb(len(entries)) + b"".join(entries)
    return bytes([number]) + leb(len(body)) + body


def function(salt):
    # (loop (local.set 1 (rotl (mul (add (local.get 1) C) (local.get 0)) K))...
    #   (br_if 0 (local.tee 0 (i32.sub (local.get 0) (i32.const 1)))))
    steps = b"".join(b"\x20\x01\x41" + bytes([(i * 7 + salt) % 64]) +
                     b"\x6a\x20\x00\x6c\x41" + bytes([i % 31 + 1]) + b"\x77\x21\x01"
                     for i in range(400))
    body = (b"\x01\x01\x7f\x03\x40" + steps +
            b"\x20\x00\x41\x01\x6b\x22\x00\x0d\x00\x0b\x20\x01\x0b")
    return leb(len(body)) + body


MODULE = (b"\0asm\1\0\0\0" + section(1, b"\x60\x01\x7f\x01\x7f") +
          section(3, *[b"\0"] * FUNCTIONS) +
          section(7, *(bytes([1, 97 + i, 0, i]) for i in range(FUNCTIONS))) +
          section(10, *(function(i) for i in range(FUNCTIONS))))


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        wasm = self.path == "/m.wasm"
        body = MODULE if wasm else PAGE
        self.send_response(200)
        self.send_header("Content-Type", "application/wasm" if wasm else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "max-age=3600")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


@contextmanager
def serve():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/"
    finally:
        server.shutdown()


def check(binary):
    with serve() as url, launch(binary, url=url) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "window.done === true"), "the hot loops", 60)

        def cached():
            # The header of what V8 writes starts with this magic number. The cache may
            # keep the code in a file of its own, apart from the one with the address.
            files = [path.read_bytes() for path in Path(browser.profile).rglob("*")
                     if "Code Cache/wasm" in str(path) and path.is_file()]
            return all(any(part in data for data in files) for part in (b"\xde\xc0", b"m.wasm"))
        until(cached, "the cache entry of the module", 15)
    print("PASS optimized WebAssembly code is cached")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: engine_wasm_cache_test.py BROWSER_BINARY")
    check(sys.argv[1])
