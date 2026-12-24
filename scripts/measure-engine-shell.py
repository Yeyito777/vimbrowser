#!/usr/bin/env python3
"""Count what one event costs the browser process with 200 tabs open.

  python3 scripts/measure-engine-shell.py NEW_BINARY [--control OLD_BINARY] [--rounds 3]

Every event comes the way a user or a tool sends it: X11 input, page script or the
IPC socket. "kinstr" is thousands of user-space instructions per event, "us" the CPU
time in microseconds, kernel included, "switches" how often a thread had to be woken
or gave up its CPU. Pages, network and GPU processes aren't counted.

Rounds alternate between the binaries. The table has the median round of each and the
largest distance of a round from it. A difference inside that distance is noise.

Needs Linux with perf, Xvfb and python3-xlib. Takes about a minute with --control.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time

from Xlib import X, XK, display
from Xlib.ext import xtest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

TABS = 200
LIVE = 8
PAGE = """<!doctype html><title>Fixture %s</title><body style="height:3000px">
<input id=f style="position:fixed;left:20px;top:20px;width:400px"><script>
let keys = 0, moves = 0, done = 0;
f.addEventListener("keyup", () => keys++);
document.addEventListener("mousemove", () => moves++);
const wait = ms => new Promise(r => setTimeout(r, ms));
async function titles(n) { for (let i = 0; i < n; i++) {
  document.title = "Fixture title " + i; await wait(12); } done++; }
async function urls(n) { for (let i = 0; i < n; i++) {
  history.replaceState(null, "", "?step=" + i); await wait(12); } done++; }
</script>"""


class Pages(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        body = (PAGE % self.path).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def session(url):
    state = ["folder=7\t0\t1024\tFixture", "active=0", "next_tab_id=900", "shader=off"]
    for i in range(TABS):
        # The tabs in use are in the window; most of the rest is below it.
        folder = 7 if i > LIVE and i % 4 == 0 else 0
        state += [f"tab={url}/some/longer/path/of/a/page-{i}?query={i}", f"tab_id={400 + i}",
                  f"tab_folder={folder}", f"tab_order={1000 + i * 1024}",
                  f"tab_pinned={'on' if i % 10 == 0 else 'off'}"]
    return "\n".join(state) + "\n"


class Count:
    """perf stat of one process, switched on only around the events."""
    EVENTS = "instructions:u,task-clock,context-switches"

    def __init__(self, pid):
        self.pid = pid

    def __call__(self, run, count):
        ctl, ack = os.pipe(), os.pipe()
        with tempfile.NamedTemporaryFile("r") as out:
            perf = subprocess.Popen(
                ["perf", "stat", "-x,", "-e", self.EVENTS, "-D", "-1", "-o", out.name,
                 "--control", f"fd:{ctl[0]},{ack[1]}", "-p", str(self.pid)],
                pass_fds=(ctl[0], ack[1]), stderr=subprocess.DEVNULL)
            try:
                for command in (b"enable\n", b"disable\n"):
                    os.write(ctl[1], command)
                    assert os.read(ack[0], 16).startswith(b"ack")
                    if command == b"enable\n":
                        run(count)
                        time.sleep(0.15)  # Work an event leaves for later.
            finally:
                perf.send_signal(signal.SIGINT)
                perf.wait(timeout=10)
                for fd in (*ctl, *ack):
                    os.close(fd)
            values = [float(line.split(",")[0]) for line in out if line[0].isdigit()]
        assert len(values) == 3, "perf cannot count this process"
        return values[0] / count / 1e3, values[1] / count * 1e3, values[2] / count


def measure(binary, url):
    with launch(binary, state=session(url)) as b:
        tabs = [400 + i for i in range(LIVE)]
        for tab in tabs[1:] + tabs[:1]:
            b.ipc("tab-focus", tab)
            until(lambda: b.json("tabs")["visible_tabid"] == tab, "tab shown")
            until(lambda: b.js(tab, "document.readyState") == "complete", "page loaded")
        first = tabs[0]
        x = display.Display(b.display)
        a = x.keysym_to_keycode(XK.string_to_keysym("a"))
        b.js(first, "f.focus()")
        until(lambda: b.json("tabs")["tabs"][0]["loading"] is False, "idle")
        b.ipc("key", "i")
        time.sleep(0.5)

        def js(code):
            return b.js(first, code)

        def keys(n):
            start = js("keys")
            for _ in range(n):
                xtest.fake_input(x, X.KeyPress, a)
                xtest.fake_input(x, X.KeyRelease, a)
                x.sync()
                time.sleep(0.004)
            until(lambda: js("keys") == start + n, "keys in the page")

        def mouse(n):
            start = js("moves")
            for i in range(n):
                xtest.fake_input(x, X.MotionNotify, x=600 + i % 200, y=300 + i % 50)
                x.sync()
                time.sleep(0.004)
            assert js("moves") > start

        def page(function, n):
            start = js("done")
            js(f"{function}({n}), 0")
            time.sleep(n * 0.012)
            until(lambda: js("done") == start + 1, function)

        def switch(n):
            for i in range(n):
                b.ipc("tab-focus", tabs[(i + 1) % LIVE])
                time.sleep(0.025)

        def ipc(*command):
            def run(n):
                for _ in range(n):
                    assert not b.ipc(*command).startswith("ERR")
            return run

        def save(n):
            for i in range(n):  # Each pin change writes the whole session.
                b.ipc("tab-pin", 590, "on" if i % 2 else "off")

        steps = {
            "key press": (keys, 200),
            "mouse move": (mouse, 300),
            "title update": (lambda n: page("titles", n), 60),
            "URL update": (lambda n: page("urls", n), 60),
            "tab switch": (switch, 40),
            "IPC tabs": (ipc("tabs"), 200),
            "IPC sidebar": (ipc("sidebar"), 100),
            "IPC status": (ipc("status"), 200),
            "IPC eval": (lambda n: [js("1+1") for _ in range(n)], 200),
            "IPC eval 1 MB": (lambda n: [js("'x'.repeat(1<<20)") for _ in range(n)], 10),
            "pin + session save": (save, 60),
        }
        count = Count(b.process.pid)
        result = {name: count(run, n) for name, (run, n) in steps.items()}
        x.close()
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control")
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_port}"
    binaries = [b for b in (args.control, args.binary) if b]
    rounds = [[measure(b, url) for b in binaries] for _ in range(args.rounds)]
    server.shutdown()

    table = {}
    for name in rounds[0][0]:
        table[name] = []
        for i in range(len(binaries)):
            values = list(zip(*(r[i][name] for r in rounds)))
            table[name].append([(statistics.median(v), max(abs(a - statistics.median(v)) for a in v))
                                for v in values])
    if args.json:
        print(json.dumps(table))
        return
    width = 27 if args.control else 17
    print(f"{'':19}" + "".join(f"{unit:>{width}}"
                               for unit in ("kinstr", "us CPU", "switches")))
    for name, sides in table.items():
        line = f"{name:19}"
        for unit in range(3):
            digits = 1 if unit == 2 else 0
            values = " -> ".join(f"{side[unit][0]:.{digits}f}" for side in sides)
            noise = max(side[unit][1] for side in sides)
            line += f"{f'{values} ±{noise:.{digits}f}':>{width}}"
        print(line)


if __name__ == "__main__":
    main()
