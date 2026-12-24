#!/usr/bin/env python3
"""Check that traces still cover the browser, the renderers and the GPU process.

Linux: python3 tests/engine_tracing_test.py build-ci/Release/vimbrowser

cdp      Tracing.start and Tracing.end over DevTools. One page is open before
         the trace starts and one opens on another site while it runs, so both
         ways a process can join a trace are used. Runs twice in one browser.
startup  --trace-startup writes a file that covers the same processes.
Each launch has a disposable profile. Requires Xvfb on Linux and websocket-client.
"""
import argparse
from contextlib import contextmanager
import http.server
import json
from pathlib import Path
import tempfile
import threading
import time
import urllib.request

import websocket

from engine_harness import launch, until

SOFTWARE_GL = ("--use-gl=angle", "--use-angle=swiftshader")
PROCESSES = {"Browser", "Renderer", "GPU Process"}
# viz events come from the GPU process, user timing only from the renderers.
CATEGORIES = "toplevel,viz,blink.user_timing"

PAGE = b"""<!doctype html><title>Trace</title><body><script>
let n = 0;
function tick() {
  document.body.style.background = `rgb(${++n % 200}, 90, 30)`;
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
// Hidden macOS windows are not drawn all the time, but timers go on.
setInterval(() => performance.mark("mark-" + location.pathname.slice(1)), 50);
</script>"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(PAGE)))
        self.end_headers()
        self.wfile.write(PAGE)


@contextmanager
def site():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield server.server_port
        finally:
            server.shutdown()


@contextmanager
def tracing(browser):
    """Collect a trace of the block. The list is filled when the block ends."""
    with urllib.request.urlopen(
            f"http://127.0.0.1:{browser.port}/json/version", timeout=5) as r:
        address = json.load(r)["webSocketDebuggerUrl"]
    sock = websocket.create_connection(address, timeout=20, suppress_origin=True)
    events = []
    try:
        def call(number, method, **params):
            sock.send(json.dumps(dict(id=number, method=method, params=params)))
            while True:
                data = json.loads(sock.recv())
                if data.get("id") == number:
                    assert "error" not in data, data
                    return
        call(1, "Tracing.start", transferMode="ReportEvents",
             traceConfig={"includedCategories": CATEGORIES.split(","),
                          "excludedCategories": ["*"]})
        yield events
        call(2, "Tracing.end")
        while True:
            data = json.loads(sock.recv())
            if data.get("method") == "Tracing.dataCollected":
                events.extend(data["params"]["value"])
            elif data.get("method") == "Tracing.tracingComplete":
                return
    finally:
        sock.close()


def summarize(events, browser_pid):
    """Return each process kind's event names, and the page marks per process."""
    kinds = {e["pid"]: e["args"]["name"] for e in events if e["name"] == "process_name"}
    kinds[browser_pid] = "Browser"  # Embedders do not name this one.
    names, marks = {}, {}
    for e in events:
        if e.get("ph") == "M":
            continue
        names.setdefault(kinds.get(e["pid"]), set()).add(e["name"])
        if e["name"].startswith("mark-"):
            marks.setdefault(e["name"], set()).add(e["pid"])
    return names, marks


def check(events, browser_pid, *pages):
    names, marks = summarize(events, browser_pid)
    counts = {kind: len(found) for kind, found in names.items()}
    missing = PROCESSES - names.keys()
    assert not missing, f"no events from {missing}, only {counts}"
    assert any(n.startswith("Display::") for n in names["GPU Process"]), \
        sorted(names["GPU Process"])[:40]
    for page in pages:
        assert marks.get(f"mark-{page}"), f"no marks from {page}: {marks}"
    return marks


def check_cdp(binary):
    with site() as port, launch(binary, url=f"http://127.0.0.1:{port}/early",
                                switches=SOFTWARE_GL, gpu=True) as b:
        until(lambda: b.json("status")["title"] == "Trace", "first page")
        for late in ("late", "again"):
            with tracing(b) as events:
                time.sleep(1)
                # localhost and 127.0.0.1 are different sites, so this page
                # starts its own renderer the first time.
                b.json("open-background-tab", f"http://localhost:{port}/{late}")
                time.sleep(2)
            marks = check(events, b.process.pid, "early", late)
            assert marks["mark-early"].isdisjoint(marks[f"mark-{late}"]), marks
    print("PASS cdp: browser, two renderers and GPU process, twice")


def check_startup(binary):
    with site() as port, tempfile.TemporaryDirectory(prefix="vb-trace-", dir="/tmp") as tmp:
        result = Path(tmp) / "trace.json"
        switches = (*SOFTWARE_GL, f"--trace-startup=-*,{CATEGORIES}",
                    f"--trace-startup-file={result}", "--trace-startup-format=json",
                    "--trace-startup-duration=6")
        with launch(binary, url=f"http://127.0.0.1:{port}/startup",
                    switches=switches, gpu=True) as b:
            def finished():
                try:
                    return json.loads(result.read_text())
                except (FileNotFoundError, ValueError):
                    return None
            trace = until(finished, "startup trace file", 30)
        check(trace["traceEvents"], b.process.pid, "startup")
    print("PASS startup: the trace file covers the same processes")


CHECKS = {"cdp": check_cdp, "startup": check_startup}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--only", choices=CHECKS)
    args = parser.parse_args()
    for name, function in CHECKS.items():
        if args.only in (None, name):
            function(args.binary)
