#!/usr/bin/env python3
"""Pointer Lock under Chrome's rules, with a real mouse and keyboard on a private Xvfb.

A page may take the pointer after a click, or again after giving it back by
itself. Escape, another tab, another window, the sidebar, a dialog and leaving
the page all take it away, and the page never sees that Escape.

Run on a Linux builder: python3 tests/engine_pointer_lock_test.py RELEASE/vimbrowser
Builds before o5/r21-pointer-lock refuse every request with UnknownError.
"""

import argparse
from contextlib import contextmanager
import http.server
import json
import threading
import time

from Xlib import X
from Xlib.ext import xtest

from engine_dialog import Input, active_page
from engine_harness import launch, until
from engine_popup_test import native_windows

# Every document reports to the top one, which keeps the log.
PAGE = b"""<!doctype html><title>lock</title>
<style>body { margin: 0; height: 100vh } iframe { position: fixed; left: 0;
  width: 200px; height: 150px; border: 0 }</style><body>
<script>
  const say = (...what) => top.postMessage(what, '*');
  const lock = () => document.body.requestPointerLock().then(() => 'ok', e => e.name)
      .then(answer => say('answer', answer));
  onclick = lock;
  onkeydown = e => say('key', e.key);
  document.onpointerlockchange = () => say('locked', !!document.pointerLockElement);
  onmousemove = e => document.pointerLockElement && say('moved', e.movementX, e.movementY);
  if (top === window) {
    window.log = [];
    onmessage = e => log.push(e.data);
    addEventListener('mousemove', e => at = [e.clientX, e.clientY]);
    for (const [url, top, box] of [['/frame', 0, 'allow-scripts'],
          [`http://localhost:${location.port}/frame`, 160]]) {
      const frame = document.createElement('iframe');
      frame.style.top = top + 'px';
      if (box) frame.sandbox = box;
      frame.src = url;
      document.body.append(frame);
    }
  }
</script>"""


class Handler(http.server.BaseHTTPRequestHandler):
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
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()
            thread.join()


class Page:
    def __init__(self, js, native, window):
        self.js, self.native, self.window = js, native, window
        # Where the page's own corner is on the screen.
        left, top, right, bottom = native.bounds(window)
        x, y = (left + 2 * right) // 3, (top + bottom) // 2
        native.focus(window)
        js("window.at = null; 1")

        def seen():
            for step in (1, 0):
                self.move(x + step, y)
            return json.loads(js("JSON.stringify(at)"))
        until(seen, "mouse over the page")
        self.settle()
        cx, cy = json.loads(js("JSON.stringify(at)"))
        self.corner = x - cx, y - cy

    def settle(self):
        time.sleep(0.2)

    def move(self, x, y):
        xtest.fake_input(self.native.x, X.MotionNotify, x=round(x), y=round(y))
        self.native.x.sync()

    def nudge(self, dx, dy):
        at = self.native.root.query_pointer()
        self.move(at.root_x + dx, at.root_y + dy)

    def log(self, kind):
        """Take everything of one kind the page has reported."""
        return json.loads(self.js(f"""JSON.stringify((() => {{
            const got = log.filter(e => e[0] === '{kind}').map(e => e.slice(1));
            log = log.filter(e => e[0] !== '{kind}');
            return got; }})())"""))

    def answer(self, why):
        got = until(lambda: self.log("answer"), f"answer: {why}")
        assert len(got) == 1, (why, got)
        return got[0][0]

    def click(self, x=500, y=300, why="click"):
        self.log("answer")
        self.native.click(self.window, round(self.corner[0] + x), round(self.corner[1] + y))
        return self.answer(why)

    def locked(self):
        return self.js("!!document.pointerLockElement")

    def ask(self, why):
        """Ask from a script, once no earlier click counts any more."""
        until(lambda: not self.js("navigator.userActivation.isActive"), "end of the click")
        self.log("answer")
        self.js("lock(); 1")
        return self.answer(why)

    def lost(self, why):
        until(lambda: [False] in self.log("locked"), f"pointer back after {why}")

    def rest(self):
        """Escape starts a pause in which the page may not ask again."""
        time.sleep(1.4)


def check_rules(page):
    """What a page can see. Stock Chrome passes this too."""
    assert page.ask("no gesture") == "NotAllowedError"
    assert page.click(100, 75, "sandboxed frame") == "SecurityError"
    page.log("locked")
    assert page.click() == "ok" and page.locked()

    page.settle()
    page.log("moved")
    # Far enough to be put back in the middle several times, which must not count.
    # Chromium only does that right, in Chrome too, if no single step jumps over
    # the outer 15% of the page, where it recentres, to somewhere outside.
    for dx, dy in ((30, 10), (-12, 0), (25, -40), *[(100, 0)] * 12):
        page.nudge(dx, dy)
        page.settle()
    moved = page.log("moved")
    assert [sum(axis) for axis in zip(*moved)] == [1243, -30], moved
    page.native.press(page.window, "j")
    until(lambda: page.log("key") == [["j"]], "a plain key in the page")

    page.log("locked")
    page.native.press(page.window, "Escape")
    page.lost("Escape")
    assert page.click(why="too soon") == "SecurityError"
    page.rest()
    assert page.ask("after Escape") == "NotAllowedError"
    assert not page.log("key"), "the page saw Escape"

    assert page.click() == "ok"
    page.log("locked")
    page.js("document.exitPointerLock(); 1")
    page.lost("the page's own exit")
    assert page.ask("again after its own exit") == "ok"
    page.native.press(page.window, "Escape")
    page.lost("Escape")
    page.rest()

    # Another site's frame, in its own process.
    assert page.click(100, 235, "other site's frame") == "ok"
    assert [True] in page.log("locked") and not page.locked()
    page.native.press(page.window, "Escape")
    page.lost("Escape in a frame")
    page.rest()
    assert not page.log("key"), "the frame saw Escape"


def check_shell(b, page, root):
    """Whatever takes the keys away from the page takes the pointer as well."""
    tab = b.json("tabs")["active_tabid"]
    mode = lambda want: until(lambda: b.json("status")["mode"] == want, want)

    def take():
        page.log("locked")
        assert page.click() == "ok"
        mode("INSERT")

    mode("WEBSITE")
    take()
    page.native.press(page.window, "Escape")
    mode("WEBSITE")
    page.rest()

    # The page's own hold on the Escape key does not count. Escape ends
    # fullscreen too, where a page may lock the pointer without a gesture.
    b.js(tab, """window.held = document.body.requestFullscreen()
        .then(() => navigator.keyboard.lock(['Escape'])).then(() => say('answer', 'held'),
                                                              e => say('answer', e.name)); 1""")
    assert page.answer("fullscreen") == "held"
    assert page.click() == "ok"
    page.log("locked")
    page.native.press(page.window, "Escape")
    page.lost("a locked Escape")
    until(lambda: not b.js(tab, "document.fullscreenElement"), "end of fullscreen")
    b.js(tab, "navigator.keyboard.unlock(); 1")
    page.rest()

    take()
    page.native.press(page.window, "Control+k")
    page.lost("moving to the sidebar")
    mode("SIDEBAR")
    page.native.press(page.window, "Control+j")
    mode("WEBSITE")

    take()
    other = page.native.root.create_window(0, 0, 9, 9, 0, X.CopyFromParent)
    other.map()
    page.native.x.sync()
    page.native.focus(other.id)
    page.lost("another window")
    other.destroy()
    page.native.focus(page.window)
    mode("WEBSITE")

    take()
    b.js(tab, "setTimeout(() => alert('hello')); 1")
    mode("WEBSITE")
    page.settle()
    page.native.press(page.window, "Return")
    page.lost("a dialog")

    take()
    b.json("open-focus-tab", root + "/other")
    active_page(b, "/other")
    page.lost("another tab")
    mode("WEBSITE")
    assert page.ask("in a background tab") == "WrongDocumentError"
    b.json("tab-focus", tab)
    active_page(b, "/page")

    take()
    b.js(tab, "location = '/next'; 1")
    active_page(b, "/next")
    mode("WEBSITE")
    assert page.ask("on the next page") == "NotAllowedError"


def run(binary):
    with site() as root, launch(binary, url=root + "/page") as b:
        tab, _ = active_page(b, "/page")
        with native_windows(b) as windows, Input(b) as native:
            window, = until(windows, "browser window")
            page = Page(lambda code: b.js(tab, code), native, window)
            check_rules(page)
            check_shell(b, page, root)
    print("PASS pointer lock: gesture, sandbox, movement, Escape, cooldown, own exit, frames, "
          "held Escape, sidebar, window, dialog, tab and navigation")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
