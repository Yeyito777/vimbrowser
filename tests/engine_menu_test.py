#!/usr/bin/env python3
"""Toolkit menus with real mouse and keys: DevTools' own right-click menu.

Web pages get the shell's own menu. DevTools gets Chromium's (ui/views), the
one with submenus, so this is where that code runs. Checks that a right click opens
it and keeps it open, submenus, Escape, a press outside, and that choosing an
item by key and by mouse runs its command.

Builds until December 2026 fail "a menu that stays open": letting go of the
right button chose the first item, so DevTools' menu closed at once.

Linux only: python3 tests/engine_menu_test.py RELEASE/vimbrowser
"""

import argparse
import json
import time
import urllib.request

from PIL import ImageChops
import websocket
from Xlib import X
from Xlib.error import BadWindow
from Xlib.ext import xtest

from engine_dialog import Input, active_page
from engine_harness import launch, until
from engine_popup_test import native_windows

# The middle of the start of the row, and the width of DevTools.
FIND_ROW = """(() => {
  const all = root => [...root.querySelectorAll('*')].flatMap(
      e => e.shadowRoot ? [e, ...all(e.shadowRoot)] : [e]);
  const row = all(document).find(e => e.matches('li') && e.textContent.includes('<p id='));
  const box = row && row.getBoundingClientRect();
  return box && box.height ? [box.left + 60, box.top + box.height / 2, innerWidth] : null;
})()"""
PAGE = "data:text/html,<title>m</title><body><p id=one>one</p></body>"


class Menus:
    def __init__(self, native, window):
        self.native, self.window = native, window
        self.x, self.root = native.x, native.root

    def shown(self):
        """The menus on the screen, outermost first, as (left, top, right, bottom)."""
        found = []
        for w in self.root.query_tree().children:
            try:
                attrs = w.get_attributes()
                if attrs.override_redirect and attrs.map_state == X.IsViewable:
                    box = self.native.bounds(w.id)
                    if box[2] - box[0] > 40 and box[3] - box[1] > 20:
                        found.append(box)
            except BadWindow:
                continue  # Closed while enumerating.
        return found

    def count(self, wanted, why):
        until(lambda: len(self.shown()) == wanted, why)
        time.sleep(0.3)  # Neither another one nor a late close.
        assert len(self.shown()) == wanted, (why, self.shown())
        return self.shown()

    def move(self, x, y):
        xtest.fake_input(self.x, X.MotionNotify, x=x, y=y)
        self.x.sync()

    def click(self, x, y, button=1):
        self.move(x, y)
        time.sleep(0.3)
        for kind in (X.ButtonPress, X.ButtonRelease):
            xtest.fake_input(self.x, kind, button)
            self.x.sync()
            time.sleep(0.1)  # As long as a person holds a button.

    def key(self, name):
        self.native.press(self.window, name)
        time.sleep(0.15)


def paragraph_in_devtools(b, bounds):
    """Screen position of the page's <p> in the docked Elements tree, once there."""
    def target():
        with urllib.request.urlopen(f"http://127.0.0.1:{b.port}/json/list", timeout=5) as r:
            return next((t for t in json.load(r) if t["url"].startswith("devtools://")), None)
    address = until(target, "DevTools", 30)["webSocketDebuggerUrl"]
    sock = websocket.create_connection(address, timeout=10, suppress_origin=True)
    try:
        def row():
            sock.send(json.dumps({"id": 1, "method": "Runtime.evaluate",
                                  "params": {"expression": FIND_ROW, "returnByValue": True}}))
            while (data := json.loads(sock.recv())).get("id") != 1:
                pass
            return data["result"]["result"].get("value")
        x, y, width = until(row, "the page's <p> in the Elements tree", 30)
    finally:
        sock.close()
    return round(bounds[2] - width + x), round(bounds[1] + y)


def run(binary):
    with launch(binary, url=PAGE, screen="1400x900x24") as b, Input(b) as native, \
            native_windows(b) as windows:
        window, = until(lambda: windows() or None, "browser window")
        tab, _ = active_page(b, "</body>")
        menus = Menus(native, window)
        elements = lambda: b.js(tab, "document.querySelectorAll('p').length")
        assert elements() == 1 and not menus.shown()

        # DevTools opens beside the page, in the same window.
        native.press(window, "Control+Shift+i")
        until(lambda: b.js(tab, "innerWidth") < 1000, "docked DevTools", 30)
        left, _, _, bottom = bounds = native.bounds(window)
        spot = paragraph_in_devtools(b, bounds)

        def open_menu():
            # The button comes up over the first item, which must not choose it.
            menus.click(*spot, button=3)
            return menus.count(1, "a menu that stays open")[0]

        # DevTools ignores clicks for a moment after its first row is there.
        for _ in range(10):
            menus.click(*spot, button=3)
            time.sleep(1.5)
            if menus.shown():
                break
        menus.count(1, "the first menu")
        menus.key("Escape")
        menus.count(0, "Escape closes the menu")

        # Go down until an item opens a submenu, then back out one at a time.
        open_menu()
        for _ in range(30):
            menus.key("Down")
            menus.key("Right")
            if len(menus.shown()) == 2:
                break
        menus.count(2, "a submenu")
        menus.key("Left")
        menus.count(1, "Left closes only the submenu")
        menus.key("Right")
        menus.count(2, "the submenu again")
        menus.key("Escape")
        menus.count(1, "Escape closes only the submenu")
        menus.key("Escape")
        menus.count(0, "Escape closes the menu")

        # A press outside closes it, wherever it lands in our window. A right
        # click there does not open another one.
        for button in (1, 3):
            open_menu()
            menus.click(left + 20, bottom - 60, button)
            menus.count(0, "a press outside closes the menu")

        # "Duplicate element" is the first item starting with d. Take it with the
        # keyboard, then with the mouse from where the keyboard lights it up.
        open_menu()
        menus.key("d")
        menus.key("Return")
        until(lambda: elements() == 2, "the item chosen by key ran")
        menus.count(0, "choosing closes the menu")
        box = open_menu()
        plain = native.shot().crop(box)
        menus.key("d")
        lit = ImageChops.difference(native.shot().crop(box), plain).getbbox()
        assert lit and lit[3] - lit[1] < 60, ("one item lights up", lit)
        menus.click(box[0] + (lit[0] + lit[2]) // 2, box[1] + (lit[1] + lit[3]) // 2)
        until(lambda: elements() == 3, "the item chosen by mouse ran")
        menus.count(0, "choosing closes the menu")
        b.close_window()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
    print("PASS")
