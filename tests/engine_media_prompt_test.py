#!/usr/bin/env python3
"""The shell's camera and microphone prompt, with real keys on a private Xvfb.

Someone typing, clicking or holding a key when the prompt appears never answers
it: only a new press after a pause does. Escape always dismisses at once. The prompt only
shows over the page that asked, not over another tab, a command line or DevTools
in use, and goes away with that page. The IPC `key` command answers without a
pause, and only allow and deny are remembered.

Run on a Linux builder: python3 tests/engine_media_prompt_test.py RELEASE/vimbrowser
Builds without the guard fail most cases.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import os
import signal
import time
import traceback

from PIL import Image, ImageChops
from Xlib import X, XK
from Xlib.ext import xtest

from engine_dialog import Input, active_page, box
from engine_frames_test import frame_js, site
from engine_harness import BrowserExited, launch, until
from engine_permission_test import FAKE_DEVICES, answer, decisions, settled, still_waiting
from engine_popup_test import native_windows

REFUSED = {"error": "NotAllowedError"}
GRANTED = {"value": "audio"}
# A real person's fast, steady typing, far below the prompt's 500 ms pause.
KEY_EVERY = 0.08

ASK = """window.out = {asked: true};
    navigator.mediaDevices.getUserMedia({audio: true}).then(
        s => { s.getTracks().forEach(t => t.stop()); window.out = {value: 'audio'}; },
        e => { window.out = {error: e.name}; });
    true"""


# The prompt's size and colours, from browser_window_internal.h and theme.h.
WIDTH, HEIGHT = 640, 124
BORDER = ALLOW = (29, 155, 240)
DENY = (15, 25, 60)


def solid(image, colour):
    """Mask of the pixels with exactly this colour."""
    r, g, b = ImageChops.difference(image, Image.new("RGB", image.size, colour)).split()
    return ImageChops.lighter(ImageChops.lighter(r, g), b).point(lambda v: 0 if v else 255)


def media_prompt(image):
    """The media prompt's corner and its allow and deny buttons, or None.

    A blank page is as dark as the prompt, so look for its border: two lines of
    exactly its width, one height apart.
    """
    mask, width = solid(image, BORDER), image.width
    rows, line = mask.tobytes(), b"\xff" * WIDTH
    lines = set()
    for y in range(image.height):
        row = rows[y * width:(y + 1) * width]
        x = row.find(line)
        if x >= 0 and row[x + WIDTH:x + WIDTH + 1] != b"\xff":
            lines.add((x, y))
    for x, y in sorted(lines):
        if (x, y + HEIGHT - 1) not in lines:
            continue
        inside = (x + 1, y + 1, x + WIDTH - 1, y + HEIGHT - 1)
        found = [box(solid(image.crop(inside), colour)) for colour in (ALLOW, DENY)]
        if all(area and filled > 0.6 and area[2] - area[0] > 80 and area[3] - area[1] > 15
               for area, filled in found):
            return (x, y), [(inside[0] + a[0], inside[1] + a[1],
                             inside[0] + a[2], inside[1] + a[3]) for a, _ in found]
    return None


def media_buttons(image):
    found = media_prompt(image)
    return found[1] if found else []


class Page:
    def __init__(self, b, native, window, port):
        self.b, self.native, self.window, self.port = b, native, window, port
        self.tab, self.tree = active_page(b, "/home")
        native.focus(window)

    def press(self, key):
        self.native.press(self.window, key)

    def child(self, path):
        """The frame showing `path`, once loaded."""
        def loaded():
            tree = self.b.json("frame-tree", self.tab)
            frame = next((f["id"] for f in tree["frames"] if f["url"].endswith(path)), None)
            try:
                ready = frame and frame_js(self.b, self.tab, frame, "document.readyState")
            except BrowserExited:
                raise
            except RuntimeError:  # Its document changed meanwhile.
                return None
            return frame if ready == "complete" else None
        return until(loaded, path)

    def mode(self, wanted, why):
        until(lambda: self.b.json("status")["mode"] == wanted, f"{wanted} mode {why}", 6)

    def ask(self):
        assert self.b.js(self.tab, ASK)

    def shows(self):
        return bool(media_buttons(self.native.shot()))

    def appears(self):
        """At once, so before the pause that lets a key answer."""
        until(self.shows, "media prompt")

    def settles(self):
        """Up long enough to take an answer. Returns the allow and deny buttons."""
        return self.native.steady_buttons(media_buttons)

    def gone(self):
        until(lambda: not self.shows(), "media prompt closed")

    def origin_line(self):
        """Picture of the prompt's origin line, once it can take an answer."""
        self.settles()
        image = self.native.shot()
        (x, y), _ = media_prompt(image)
        return image.crop((x + 1, y + 30, x + WIDTH - 1, y + 52))

    def unanswered(self, why):
        assert answer(self.b, self.tab) is None, (why, answer(self.b, self.tab))
        assert not decisions(self.b), (why, decisions(self.b))

    def write(self):
        """Put the page's text field in insert mode."""
        assert self.b.js(self.tab, "document.getElementById('text').focus(); true")
        self.press("i")
        self.mode("INSERT", "after i")

    def written(self):
        return self.b.js(self.tab, "document.getElementById('text').value")


@contextmanager
def opened(binary):
    with site() as port, \
            launch(binary, url=f"http://127.0.0.1:{port}/home", switches=[FAKE_DEVICES]) as b, \
            native_windows(b) as windows, Input(b) as native:
        active_page(b, "/home")
        window, = until(windows, "native window")
        yield Page(b, native, window, port)


def typing(binary):
    """Every answer key, typed on without a break while the prompt comes up."""
    with opened(binary) as p:
        p.write()
        seen_at, slowest, last = None, 0, time.monotonic()
        started = last
        asked = False
        while seen_at is None or time.monotonic() < seen_at + 2:
            for key in ("a", "y", "d", "n"):
                p.press(key)
                now = time.monotonic()
                slowest, last = max(slowest, now - last), now
                time.sleep(KEY_EVERY)
            if not asked and len(p.written()) >= 8:
                p.ask()
                asked = True
            if asked and seen_at is None and p.shows():
                seen_at = time.monotonic()
            assert time.monotonic() < started + 20, "no prompt while typing"
        assert slowest < 0.4, f"the test itself paused for {slowest:.2f} s"
        p.unanswered("typing through the prompt")
        p.settles()
        p.press("a")
        assert settled(p.b, p.tab, "a after a pause") == GRANTED
        assert len(decisions(p.b)) == 1, decisions(p.b)


def held(binary):
    """A key held since before the prompt repeats, and never answers."""
    with opened(binary) as p:
        p.write()
        code = p.native.x.keysym_to_keycode(XK.string_to_keysym("y"))
        try:
            xtest.fake_input(p.native.x, X.KeyPress, code)
            p.native.x.sync()
            until(lambda: len(p.written()) > 3, "the held key to repeat")
            p.ask()
            p.appears()
            still_waiting(p.b, p.tab, "a held key", 1.5)
        finally:
            xtest.fake_input(p.native.x, X.KeyRelease, code)
            p.native.x.sync()
        p.unanswered("a held key")
        p.press("Escape")
        assert settled(p.b, p.tab, "Escape") == REFUSED


def answers(binary):
    with opened(binary) as p:
        # Escape needs no pause and is not remembered.
        p.ask()
        p.appears()
        p.press("Escape")
        assert settled(p.b, p.tab, "Escape at once") == REFUSED
        p.gone()
        assert not decisions(p.b), decisions(p.b)

        # Automation needs no pause either.
        p.ask()
        p.appears()
        p.b.json("key", "escape")
        assert settled(p.b, p.tab, "IPC escape at once") == REFUSED
        p.gone()

        p.ask()
        p.settles()
        p.press("d")
        assert settled(p.b, p.tab, "d after a pause") == REFUSED
        p.gone()
        denied = decisions(p.b)
        assert list(denied) == ["media_permission_deny=1"], denied
        p.ask()
        assert settled(p.b, p.tab, "remembered denial") == REFUSED


def click_allows(binary):
    with opened(binary) as p:
        p.ask()
        (left, top, right, bottom), _ = p.settles()
        p.native.click(p.window, (left + right) // 2, (top + bottom) // 2)
        assert settled(p.b, p.tab, "click on allow") == GRANTED
        p.gone()
        p.ask()
        assert settled(p.b, p.tab, "remembered grant") == GRANTED


def rapid_clicks(binary):
    """Someone clicking away where Allow comes up never answers, until they pause."""
    with opened(binary) as p:
        p.ask()
        (left, top, right, bottom), _ = p.settles()
        p.press("Escape")
        assert settled(p.b, p.tab, "Escape") == REFUSED
        p.gone()

        def click():
            for kind in (X.ButtonPress, X.ButtonRelease):
                xtest.fake_input(p.native.x, kind, 1)
                p.native.x.sync()
        at = (left + right) // 2, (top + bottom) // 2
        p.native.click(p.window, *at)
        seen_at, slowest, last = None, 0, time.monotonic()
        started = last
        p.ask()
        while seen_at is None or time.monotonic() < seen_at + 2:
            click()
            now = time.monotonic()
            slowest, last = max(slowest, now - last), now
            time.sleep(KEY_EVERY)
            if seen_at is None and p.shows():
                seen_at = time.monotonic()
            assert time.monotonic() < started + 20, "no prompt while clicking"
        assert slowest < 0.4, f"the test itself paused for {slowest:.2f} s"
        p.unanswered("clicking through the prompt")
        assert p.shows(), "clicking away must not close the prompt"
        time.sleep(0.7)  # The pause that makes the next click deliberate.
        p.native.click(p.window, *at)
        assert settled(p.b, p.tab, "click after a pause") == GRANTED
        p.gone()
        assert len(decisions(p.b)) == 1, decisions(p.b)


def long_origin(binary):
    """A site too long to show keeps its end and port, which say whose it is."""
    with opened(binary) as p:
        def line(start, end, port=p.port):
            host = ".".join((start, "a" * 60, "b" * 60, end, "localhost"))
            path = f"/{start}-{end}-{port}"  # New each time, to tell the pages apart.
            p.b.js(p.tab, f"location.href = 'http://{host}:{port}{path}'; true")
            active_page(p.b, path)
            p.ask()
            picture = p.origin_line()
            p.press("Escape")
            assert settled(p.b, p.tab, "Escape") == REFUSED
            p.gone()
            return picture.tobytes()

        shown = line("accounts-google-com", "evil")
        assert line("accounts-example-com", "evil") == shown, "only the hidden start differs"
        assert line("accounts-google-com", "good") != shown, "the site's end must be shown"
        with site() as port:
            assert line("accounts-google-com", "evil", port) != shown, "the port must be shown"
        assert not decisions(p.b), decisions(p.b)


def closed_tab(binary):
    """Closing a tab takes its prompt along and leaves the next tab's alone."""
    with opened(binary) as p:
        first = p.tab
        other = p.b.json("open-background-context-tab-brief", "isolated",
                         f"http://localhost:{p.port}/other")["tab"]["id"]
        p.b.ipc("tab-focus", other)
        active_page(p.b, "/other")
        assert p.b.js(other, ASK)
        p.appears()
        p.b.ipc("tab-close", other)
        p.gone()
        p.b.ipc("tab-focus", first)
        active_page(p.b, "/home")
        time.sleep(0.7)  # Past the pause, had a prompt stayed.
        p.press("n")
        assert not decisions(p.b), decisions(p.b)
        p.ask()
        p.settles()
        p.press("a")
        assert settled(p.b, first, "the remaining tab's own prompt") == GRANTED
        saved, = decisions(p.b).values()
        assert saved.startswith(f"http://127.0.0.1:{p.port}"), saved


def automation(binary):
    with opened(binary) as p:
        p.ask()
        p.appears()
        p.b.json("key", "y")
        assert settled(p.b, p.tab, "IPC y at once") == GRANTED


def other_tab(binary):
    with opened(binary) as p:
        first = p.tab
        other = p.b.json("open-background-context-tab-brief", "isolated",
                         f"http://localhost:{p.port}/other")["tab"]["id"]
        until(lambda: p.b.js(other, "document.readyState") == "complete", "other page")
        assert p.b.js(other, ASK)
        still_waiting(p.b, other, "a tab in the background")
        assert not p.shows(), "a background tab's prompt over another page"

        p.b.ipc("tab-focus", other)
        p.appears()
        p.b.ipc("tab-focus", first)
        p.gone()
        p.press("a")  # For this page, which did not ask.
        still_waiting(p.b, other, "a key typed in another tab")
        assert not decisions(p.b), decisions(p.b)

        p.b.ipc("tab-focus", other)
        p.settles()
        p.press("a")
        assert settled(p.b, other, "answer in its own tab") == GRANTED
        saved, = decisions(p.b).values()
        assert saved.startswith(f"http://localhost:{p.port}"), saved


def command_line(binary):
    with opened(binary) as p:
        p.press("Shift+semicolon")
        p.mode("CMD-I", "after :")
        p.ask()
        for key in ("a", "y"):
            still_waiting(p.b, p.tab, "a prompt behind the command line", 0.7)
            p.press(key)
        still_waiting(p.b, p.tab, "keys typed in the command line")
        p.mode("CMD-I", "after typing")
        p.unanswered("the command line")
        p.press("Escape")  # Closes the command line, not the prompt.
        p.mode("WEBSITE", "after Escape")
        p.settles()
        p.unanswered("closing the command line")
        p.press("a")
        assert settled(p.b, p.tab, "answer after the command line") == GRANTED


def devtools(binary):
    with opened(binary) as p:
        p.press("Control+semicolon")
        until(lambda: p.b.json("status")["mode"].startswith("DEV-"), "DevTools in use")
        p.ask()
        for key in ("a", "y"):
            still_waiting(p.b, p.tab, "a prompt behind DevTools", 0.7)
            p.press(key)
        still_waiting(p.b, p.tab, "keys typed in DevTools")
        p.unanswered("DevTools")
        p.press("Control+semicolon")
        p.mode("WEBSITE", "after closing DevTools")
        p.settles()
        p.press("a")
        assert settled(p.b, p.tab, "answer after DevTools") == GRANTED


def navigation(binary):
    with opened(binary) as p:
        def visit(name, path):
            assert p.b.js(p.tab, f"document.getElementsByName('{name}')[0].src = '{path}'; true")
            p.child(path)

        # Another frame's page leaves the prompt alone. The asking frame's does not.
        p.ask()
        p.appears()
        visit("remote", "/elsewhere")
        p.settles()
        p.unanswered("a page in another frame")
        p.press("Escape")
        assert settled(p.b, p.tab, "Escape") == REFUSED
        p.gone()

        assert frame_js(p.b, p.tab, p.child("/local"), ASK)
        p.appears()
        visit("local", "/later")
        p.gone()

        p.ask()
        p.appears()
        p.b.js(p.tab, "location.href = '/next'; true")
        active_page(p.b, "/next")
        p.gone()
        time.sleep(0.7)  # Past the pause, had a prompt stayed.
        p.press("n")
        p.mode("WEBSITE", "on the next page")
        assert not decisions(p.b), decisions(p.b)


def gone_frame(binary):
    """A removed frame or a crashed page takes its prompt along."""
    with opened(binary) as p:
        assert frame_js(p.b, p.tab, p.child("/local"), ASK)
        p.appears()
        assert p.b.js(p.tab, "document.getElementsByName('local')[0].remove(); true")
        p.gone()
        p.press("Shift+semicolon")
        p.mode("CMD-I", "after the frame was removed")
        p.press("Escape")
        p.mode("WEBSITE", "after Escape")

        p.ask()
        p.appears()
        for process in p.b.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]:
            if process["type"] == "renderer":
                os.kill(process["id"], signal.SIGKILL)
        p.gone()
        assert not decisions(p.b), decisions(p.b)


def no_origin(binary):
    """A sandboxed frame has no origin to show or remember.

    Chromium refuses it before the shell is asked, hence the other error.
    """
    with opened(binary) as p:
        assert p.b.js(p.tab, """const f = document.createElement('iframe');
            f.sandbox = 'allow-scripts'; f.allow = 'microphone *'; f.src = '/sandboxed';
            document.body.append(f); true""")
        frame = p.child("/sandboxed")
        assert frame_js(p.b, p.tab, frame, "self.origin") == "null"
        assert frame_js(p.b, p.tab, frame, ASK)
        result = until(lambda: frame_js(p.b, p.tab, frame, "window.out.error || window.out.value"),
                       "sandboxed request")
        assert result in ("SecurityError", REFUSED["error"]), result
        assert not p.shows() and not decisions(p.b), decisions(p.b)


CASES = {run.__name__.replace("_", " "): run for run in (
    typing, held, answers, click_allows, rapid_clicks, long_origin, automation,
    other_tab, closed_tab, command_line, devtools, navigation, gone_frame,
    no_origin)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary

    def run(name):
        try:
            CASES[name](binary)
        except Exception:
            return name, traceback.format_exc()
        return name, None
    failures = []
    with ThreadPoolExecutor(3) as pool:
        for name, error in pool.map(run, CASES):
            print(f"FAIL {name}\n{error}" if error else f"PASS {name}", flush=True)
            if error:
                failures.append(name)
    if failures:
        raise SystemExit("FAILED: " + ", ".join(failures))
    print("PASS all media prompt checks", flush=True)


if __name__ == "__main__":
    main()
