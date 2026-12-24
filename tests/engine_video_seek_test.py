#!/usr/bin/env python3
"""Check that a paused video shows the last of two quick seeks. Linux only.

Opt-in, no other script runs it: python3 tests/engine_video_seek_test.py BINARY

A frame that reaches VideoFrameSubmitter before the display compositor has
acknowledged the previous one is held back, and must follow once the ack is in.
To delay the ack, this stops the GPU process of its own disposable browser,
seeks, and continues it. Each round starts with red on screen:
  one     one seek, to blue, while stopped. Control, must show blue
  two     lime then blue while stopped. Lime on screen means blue was lost
  thawed  the same two seeks without the stop, only reported
A round counts only if the page saw every seek finish during the stop. If the
last "two" was stale, a forced resubmission shows whether only that was missing.

Exit: 0 passed, 1 a frame was lost, 2 a control or the setup failed.
Requires Xvfb, python3-pil and python3-websocket.
"""
import argparse
import base64
from contextlib import contextmanager, suppress
import http.server
import json
import os
from pathlib import Path
import select
import signal
import sys
import threading
import time

from engine_gl_test import MODES, gpu_process, screenshot
from engine_harness import launch, until

# Half a second each of red, lime, blue and white. The clip in engine_gl_test.js
# has two pictures, too few to tell the first, the lost and the last frame apart.
CLIP = (
    "GkXfo59ChoEBQveBAULygQRC84EIQoKEd2VibUKHgQJChYECGFOAZwEAAAAAAAQ8EU2bdLpNu4tTq4QVSalmU6yBoU27"
    "i1OrhBZUrmtTrIHGTbuMU6uEElTDZ1OsggETTbuMU6uEHFO7a1OsggPu7AEAAAAAAABZAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAVSalmoCrXsYMPQkBNgIRMYXZmV0GETGF2ZkSJiECfQAAAAAAAFlSua8iuAQAAAAAAAD/XgQFzxYgAAAAAAAAAAZyB"
    "ACK1nIN1bmSIgQCGhVZfVlA4g4EBI+ODhAX14QDgkLCBQLqBQJqBAlWwhFW5gQESVMNn0HNzzWPAi2PFiAAAAAAAAAAB"
    "Z8iYRaOHRU5DT0RFUkSHi0xhdmMgbGlidnB4Z8ihRaOIRFVSQVRJT05Eh5MwMDowMDowMi4wMDAwMDAwMDAAH0O2dUKA"
    "54EAo8SBAACA0AMAnQEqQABAAABHCIWFiIWEiAICAnWqA/gD+gIHGkZGAXDHSEvEAP79bvP/45k3MMT/jm3/8WE8DijI"
    "//FRAKOWgQBkANEBAAEQJAAYABhYL/QACI6AAKOWgQDIANEBAAEQJAAYABhYL/QACI6AAKOWgQEsANEBAAEQJAAYABhY"
    "L/QACI6AAKOWgQGQANEBAAEQJAAYABhYL/QACI6AAKPEgQH0gNADAJ0BKkAAQAAARwiFhYiFhIgCAgJ1qgP4A/oCBxpH"
    "HyRN6oLUgsD+8XIP/yQevJ8e//KEP/7M82/+TL/7LYCjloECWADRAQABECQAGAAYWC/0AAiOgACjloECvADRAQABECQA"
    "GAAYWC/0AAiOgACjloEDIADRAQABECQAGAAYWC/0AAiOgACjloEDhADRAQABECQAGAAYWC/0AAiOgACjw4ED6ICQAwCd"
    "ASpAAEAAAEcIhYWIhYSIAgICdaoD+AIG6EFcMdITAFVYAP7/TRL//FhX8WFfxYV/8WFf/PzO7cX85gCjloEETADRAQAB"
    "ECQAGAAYWC/0AAiOgACjloEEsADRAQABECQAGAAYWC/0AAiOgACjloEFFADRAQABECQAGAAYWC/0AAiOgACjloEFeADR"
    "AQABECQAGAAYWC/0AAiOgACjqoEF3IDwAgCdASpAAEAAAEcIhYWIhYSIAgIABnA8QmAKsiD3MAD+/6PeAKOWgQZAANEB"
    "AAEQJAAYABhYL/QACI6AAKOWgQakANEBAAEQJAAYABhYL/QACI6AAKOWgQcIANEBAAEQJAAYABhYL/QACI6AAKOWgQds"
    "ANEBAAEQJAAYABhYL/QACI6AABxTu2vJu4+zgQC3iveBAfGCAWjwgQO7kLOCAfS3iveBAfGCAWjwgam7kbOCA+i3i/eB"
    "AfGCAWjwggFPu5GzggXct4v3gQHxggFo8IIB9A==")
COLORS = {"red": (255, 0, 0), "lime": (0, 255, 0), "blue": (0, 0, 255)}
AT = {"red": .25, "lime": .75, "blue": 1.25}
START_DELAY = .4

PAGE = """<!doctype html><title>Paused seeks</title>
<style>body { margin: 0; background: #456; }
video { position: fixed; width: 100%; height: 100%; object-fit: fill; }</style>
<video muted playsinline preload="auto"></video>
<script>
const video = document.querySelector("video");
let marks = null, failure = null;
const seek = time => new Promise((resolve, reject) => {
  setTimeout(() => reject(Error("no seeked event for " + time)), 20000);
  video.addEventListener("seeked", () => setTimeout(resolve), {once: true});
  video.currentTime = time;
});
function seekAll(times, delay) {
  marks = null;
  setTimeout(async () => {
    try {
      const begun = Date.now();
      for (const time of times) await seek(time);
      marks = {begun, done: Date.now()};
    } catch (e) {
      failure = e.message;
    }
  }, delay);
}
function decoded() {
  const ctx = document.createElement("canvas").getContext("2d", {willReadFrequently: true});
  ctx.drawImage(video, 0, 0, 8, 8);
  return [...ctx.getImageData(4, 4, 1, 1).data];
}
video.onerror = () => { failure = video.error.message; };
video.onloadeddata = () => seekAll([1.75, 1.25, .75, .25], 0);
const clip = Uint8Array.from(atob("CLIP"), c => c.charCodeAt(0));
video.src = URL.createObjectURL(new Blob([clip], {type: "video/webm"}));
</script>""".replace("CLIP", CLIP).encode()


class Unproven(Exception):
    """Something other than the behavior under test went wrong."""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(PAGE)))
        self.end_headers()
        self.wfile.write(PAGE)


def process_stat(pid):
    """State, parent and session. The name before them may contain anything."""
    fields = Path(f"/proc/{pid}/stat").read_text().rpartition(")")[2].split()
    return fields[0], int(fields[1]), int(fields[3])


def started_by(root, pid):
    """Whether pid is in the session or below the process this test started."""
    if process_stat(pid)[2] == root:
        return True
    while pid > 1 and pid != root:
        pid = process_stat(pid)[1]
    return pid == root


@contextmanager
def own_gpu_process(browser):
    """The browser's GPU process as (pid, pidfd), verified to be ours."""
    pid = gpu_process(browser)
    if not pid:
        raise Unproven("the browser has no single GPU process")
    pidfd = os.pidfd_open(pid)
    try:
        # Check only now: while the process behind the pidfd lives, its number
        # can't be reused, so these answers are about the process we'd signal.
        ours = started_by(browser.process.pid, pid) and gpu_process(browser) == pid
        if not ours or select.select([pidfd], [], [], 0)[0]:
            raise Unproven(f"process {pid} is not this browser's GPU process")
        yield pid, pidfd
    finally:
        os.close(pidfd)


@contextmanager
def stopped(pid, pidfd):
    try:
        signal.pidfd_send_signal(pidfd, signal.SIGSTOP)
        until(lambda: process_stat(pid)[0] == "T", "the GPU process to stop", 2)
        yield
    finally:
        with suppress(ProcessLookupError):
            signal.pidfd_send_signal(pidfd, signal.SIGCONT)


def name_of(pixel):
    return next((name for name, color in COLORS.items()
                 if all(abs(a - b) <= 16 for a, b in zip(pixel, color))), str(pixel))


class Player:
    def __init__(self, browser):
        self.browser = browser
        self.tab = browser.json("tabs")["active_tabid"]
        until(lambda: self.js("typeof seekAll === 'function'"), "the page")

    def js(self, code):
        return self.browser.js(self.tab, code)

    def seek(self, colors, delay=0):
        self.js(f"seekAll({json.dumps([AT[c] for c in colors])}, {delay * 1000}); true")

    def finished(self):
        until(lambda: self.js("marks !== null || failure !== null"), "the seeks", 25)
        if failure := self.js("failure"):
            raise Unproven(failure)
        return json.loads(self.js("JSON.stringify(marks)"))

    def shows(self, color, seconds=3):
        """The color on screen, once it's the wanted one or time is up."""
        deadline = time.monotonic() + seconds
        while True:
            image = screenshot(self.browser, self.tab)
            got = name_of(image.getpixel((image.width // 2, image.height // 2)))
            if got == color or time.monotonic() > deadline:
                return got
            time.sleep(.05)

    def round(self, colors, stop):
        for hold in (1.2, 2.4, 4.8):
            self.seek(["red"])
            self.finished()
            if (got := self.shows("red", 5)) != "red":
                raise Unproven(f"{got} on screen instead of red before the round")
            time.sleep(.3)  # For the ack of red.
            with own_gpu_process(self.browser) as (pid, pidfd):
                self.seek(colors, START_DELAY if stop else 0)
                if stop:
                    with stopped(pid, pidfd):
                        # Don't ask the browser anything, it may be waiting too.
                        begin = time.time() * 1000
                        time.sleep(START_DELAY + hold)
                        end = time.time() * 1000
                marks = self.finished()
                if stop and not begin < marks["begun"] <= marks["done"] < end - 100:
                    continue
                screen = self.shows(colors[-1])
                decoded = name_of(json.loads(self.js("JSON.stringify(decoded())"))[:3])
                if decoded != colors[-1] or gpu_process(self.browser) != pid:
                    raise Unproven(f"decoded {decoded}, or the GPU process was replaced")
                return screen
        raise Unproven("the seeks never finished during the stop")


def run(binary, mode, rounds):
    result = {"mode": mode, "one": [], "two": [], "thawed": []}
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            with launch(binary, url=f"http://127.0.0.1:{server.server_port}/",
                        switches=MODES[mode]) as browser:
                player = Player(browser)
                player.finished()
                for _ in range(rounds):
                    result["one"].append(player.round(["blue"], stop=True))
                    result["thawed"].append(player.round(["lime", "blue"], stop=False))
                    result["two"].append(player.round(["lime", "blue"], stop=True))
                if result["two"][-1] != "blue":
                    player.js("video.requestVideoFrameCallback(() => {}); true")
                    result["after_resubmission"] = player.shows("blue")
        finally:
            server.shutdown()
    if set(result["one"]) != {"blue"} or not set(result["two"]) <= {"blue", "lime"}:
        raise Unproven(f"unexpected colors on screen: {result}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--mode", choices=("none", "software"), default="none",
                        help="as in engine_gl_test.py")
    parser.add_argument("--rounds", type=int, choices=range(1, 21), default=3, metavar="1-20")
    args = parser.parse_args()
    if not sys.platform.startswith("linux"):
        parser.error("Linux only")
    # Unwind on a timeout's SIGTERM too, or the GPU process would stay stopped.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(2))
    try:
        result = run(args.binary, args.mode, args.rounds)
    except Exception as error:  # Python would exit 1, which means a lost frame.
        print(f"Proves nothing: {type(error).__name__}: {error}", file=sys.stderr)
        raise SystemExit(2)
    print(json.dumps(result, indent=2))
    raise SystemExit("lime" in result["two"])


if __name__ == "__main__":
    main()
