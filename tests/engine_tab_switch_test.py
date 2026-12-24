#!/usr/bin/env python3
"""Check what the window shows while tabs change, on a private X server.

python3 tests/engine_tab_switch_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

Goes through more tabs than the sidebar has rows, shows and hides folders, keeps
hidden tabs active, captures hidden tabs, blinks the command line's cursor and
scrolls the sidebar below the mouse.
With --control, the whole window must look like the other build's at each step.
Requires Pillow, websocket-client and python-xlib.
"""
import argparse
import base64
import colorsys
import http.server
import io
import json
import threading
import time
import urllib.request

from PIL import Image, ImageChops
import websocket
from Xlib import X, XK, display
from Xlib.ext import xtest

from engine_harness import launch, until

TABS = 60
# A place on a row of the sidebar.
MOUSE = (60, 300)


def color(i):
    return tuple(round(c * 255) for c in colorsys.hls_to_rgb(i * 47 % 360 / 360, .6, .7))


class Pages(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        i = int(self.path.strip("/") or 0) if self.path.strip("/").isdigit() else 0
        body = (f"<!doctype html><title>page {i}</title>"
                f"<body style='background: rgb{color(i)}'>").encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def session(url):
    lines = ["folder=1\t0\t50\tProgramming", "folder=2\t1\t10\tNested",
             "folder_pinned=1", "active=1", "shader=off"]
    for i in range(TABS):
        folder = 2 if i == TABS - 1 else 1 if i >= TABS - 4 else 0
        lines += [f"tab={url}/{i}", f"tab_id={100 + i}", f"tab_folder={folder}",
                  f"tab_order={100 + i}", f"tab_pinned={'on' if i == 0 else 'off'}"]
    return "\n".join(lines) + "\n"


class Window:
    def __init__(self, browser):
        self.browser = browser
        self.x = display.Display(browser.display)
        self.root = self.x.screen().root

    def image(self):
        size = self.root.get_geometry()
        data = self.root.get_image(0, 0, size.width, size.height, X.ZPixmap, 0xffffffff)
        return Image.frombytes("RGB", (size.width, size.height), data.data, "raw", "BGRX")

    def page(self):
        return self.image().getpixel((800, 400))

    def settled(self):
        """The window once it has not changed for half a second."""
        last, since = self.image(), time.monotonic()
        while time.monotonic() - since < .5:
            time.sleep(.05)
            now = self.image()
            if ImageChops.difference(now, last).getbbox():
                last, since = now, time.monotonic()
        return last

    def key(self, *names):
        codes = [self.x.keysym_to_keycode(XK.string_to_keysym(name)) for name in names]
        for code in codes:
            xtest.fake_input(self.x, X.KeyPress, code)
        for code in reversed(codes):
            xtest.fake_input(self.x, X.KeyRelease, code)
        self.x.sync()

    def move(self, x, y):
        self.root.warp_pointer(x, y)
        self.x.sync()

    def click(self, button):
        xtest.fake_input(self.x, X.ButtonPress, button)
        xtest.fake_input(self.x, X.ButtonRelease, button)
        self.x.sync()

    def show(self, i):
        self.browser.ipc("tab-focus", 100 + i)
        until(lambda: self.page() == color(i), f"tab {i} in the window", 30)


def connect(browser, i):
    def target():
        targets = json.load(urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list"))
        return next((t for t in targets if t["url"].endswith(f"/{i}")), None)
    return websocket.create_connection(until(target, "the target")["webSocketDebuggerUrl"],
                                       timeout=20, suppress_origin=True)


def call(ws, method, **params):
    ws.send(json.dumps({"id": 1, "method": method, "params": params}))
    while True:
        message = json.loads(ws.recv())
        if message.get("id") == 1:
            assert "error" not in message, message
            return message["result"]


def middle(data):
    image = Image.open(io.BytesIO(base64.b64decode(data))).convert("RGB")
    return image.getpixel((image.width // 2, image.height // 2))


def run(binary, url):
    views = {}
    with launch(binary, state=session(url)) as b:
        w = Window(b)
        # Each step past the last visible row moves all of them by one.
        for i in range(1, TABS - 4):
            w.show(i)
            if i in (1, 20) or i > TABS - 9:
                views[f"down {i}"] = w.settled()
        for i in (TABS - 6, 30, 9, 10, 2, 1, 0):
            w.show(i)
            views[f"up {i}"] = w.settled()
        # The folder's rows replace the others, and the title row gets a bold font.
        for i in (TABS - 4, TABS - 1, TABS - 2, 40, 3):
            w.show(i)
            views[f"folder {i}"] = w.settled()

        # A tab which is kept active is shown behind the visible one.
        b.ipc("tab-activity", 105, 60000)
        time.sleep(.3)
        assert w.page() == color(3), "the active tab covers the visible one"
        for i in (7, 2, 8):
            w.show(i)
            time.sleep(.2)
            assert w.page() == color(i), "the active tab covers a newly shown one"
        w.show(5)
        w.show(8)
        b.ipc("tab-activity", 105, 0)
        time.sleep(.3)
        assert w.page() == color(8), "wrong tab after the lease"
        for i in (5, 8):
            w.show(i)
        views["after the lease"] = w.settled()

        # Hidden tabs can be captured, and still show up afterwards.
        ws = connect(b, 12)
        shot = middle(call(ws, "Page.captureScreenshot", format="png")["data"])
        assert shot == color(12), f"screenshot of a hidden tab: {shot}"
        ws.close()
        assert w.page() == color(8), "a capture changed the window"
        w.show(12)
        views["captured 12"] = w.settled()

        # The cursor of the command line blinks at its place.
        w.key("Escape")
        w.key("Shift_L", "semicolon")
        for letter in "open":
            w.key(letter)
        time.sleep(.6)
        phases = {}
        end = time.monotonic() + 2.5
        while time.monotonic() < end:
            image = w.image()
            phases[image.tobytes()] = image
            time.sleep(.03)
        assert len(phases) == 2, f"{len(phases)} looks of the command line"
        first, second = sorted(phases)
        box = ImageChops.difference(phases[first], phases[second]).getbbox()
        assert box[2] - box[0] <= 2 and 8 <= box[3] - box[1] <= 24, f"cursor at {box}"
        views["cursor on"], views["cursor off"] = phases[first], phases[second]
        w.key("Escape")
        views["command line closed"] = w.settled()

        # The rows of the sidebar move below a mouse that stays where it is.
        # The selected tab is further up and also marked.
        plain = w.settled()
        w.move(*MOUSE)
        views["mouse on a row"] = w.settled()
        row = ImageChops.difference(plain, views["mouse on a row"]).getbbox()
        assert row and row[1] <= MOUSE[1] < row[3] and row[3] - row[1] < 40, f"hover at {row}"
        hover = views["mouse on a row"].getpixel((row[0], MOUSE[1]))
        for step, button in enumerate((5, 5, 5, 4, 5, 4, 4, 4)):
            w.click(button)
            image = views[f"wheel {step}"] = w.settled()
            marked = [y for y in range(row[1] - 24, row[3] + 24)
                      if image.getpixel((row[0], y)) == hover]
            assert marked and row[1] <= marked[0] and marked[-1] < row[3], \
                f"after wheel step {step} the marked row is at {marked}, not {row}"
        w.click(5)
        w.settled()
        w.click(1)
        views["clicked row"] = w.settled()
        assert w.page() != color(12), "the click on a row did nothing"
    return views


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control", help="an earlier build that must look the same")
    args = parser.parse_args()
    # Both builds show the same addresses.
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_port}"
    views = run(args.binary, url)
    if args.control:
        control = run(args.control, url)
        different = {view: ImageChops.difference(image, control[view]).getbbox()
                     for view, image in views.items()}
        different = {view: box for view, box in different.items() if box}
        for view in different:
            views[view].save(f"/tmp/tab-switch-{view.replace(' ', '-')}-new.png")
            control[view].save(f"/tmp/tab-switch-{view.replace(' ', '-')}-control.png")
        assert not different, f"differs from the control: {different}"
    print(json.dumps({"views": len(views), "compared": bool(args.control)}))


if __name__ == "__main__":
    main()
