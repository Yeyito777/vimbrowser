#!/usr/bin/env python3
"""Private Xvfb test of the native sidebar, menus and large restored sessions."""

import argparse
import statistics
import time

from Xlib import X, display
from Xlib.ext import xtest

from engine_harness import launch, until
from engine_lifecycle_test import pages


def session(url, count):
    lines = ["folder=1\t0\t50\tProgramming", "folder=2\t1\t10\tNested",
             "folder_pinned=1", "active=0", "shader=off"]
    for i in range(count):
        folder = (2 if i == count - 1 else 1 if i >= count - 4 else 0)
        lines += [f"tab={url}/entry-{i}", f"tab_id={100+i}",
                  f"tab_folder={folder}", f"tab_order={100+i}",
                  f"tab_pinned={'on' if i == 0 else 'off'}"]
    return "\n".join(lines) + "\n"


class Mouse:
    def __init__(self, b, scale):
        self.x = display.Display(b.display)
        self.root = self.x.screen().root
        self.scale = scale
        delete = self.x.intern_atom("WM_DELETE_WINDOW")

        def top():
            visible = [w for w in self.root.query_tree().children
                       if w.get_attributes().map_state == X.IsViewable and
                       delete in (w.get_wm_protocols() or [])]
            if len(visible) == 1:
                return visible[0]

        w = until(top, "main window")
        self.origin = self.root.translate_coords(w, 0, 0)

    def coords(self, x, y):
        return (self.origin.x + round(x * self.scale),
                self.origin.y + round(y * self.scale))

    def at(self, x, y, button=None):
        px, py = self.coords(x, y)
        xtest.fake_input(self.x, X.MotionNotify, x=px, y=py)
        if button:
            xtest.fake_input(self.x, X.ButtonPress, button)
            xtest.fake_input(self.x, X.ButtonRelease, button)
        self.x.sync()

    def rgb(self, x, y):
        px, py = self.coords(x, y)
        image = self.root.get_image(px, py, 1, 1, X.ZPixmap, 0xffffffff)
        return image.data[:3][::-1].hex()


def navigate(b, repetitions):
    # Measure the same synchronous IPC key and status path at each tab count.
    b.json("sidebar-focus", "sidebar")
    b.json("sidebar-select", "tab", 101)
    samples = []
    for _ in range(repetitions):
        start = time.perf_counter()
        for key in ("j", "k") * 50:
            state = b.json("key", key)
            assert state["sidebar_selected_id"] == (102 if key == "j" else 101)
            assert state["active_tabid"] == 100
        samples.append((time.perf_counter() - start) * 1000)
    print("100 sidebar keys (ms)", [round(s, 1) for s in samples],
          "median", round(statistics.median(samples), 1), flush=True)


def verify_menu(b, mouse):
    b.json("sidebar-focus", "web")
    tab = b.json("status")["active_tabid"]
    # A leaked click on the anchor is deliberately inert. Only the browser's
    # native "open link here" item can navigate the initiating tab to /menu.
    assert b.js(tab, """document.body.innerHTML =
      '<a href="/menu" style="position:fixed;inset:0;background:#14713e">Link</a>';
      document.querySelector("a").onclick = e => e.preventDefault(); true""")
    until(lambda: mouse.rgb(340, 180) == "14713e", "link painted")
    mouse.at(340, 180, 3)
    until(lambda: mouse.rgb(352, 190) != "14713e", "native menu open")
    mouse.at(900, 90, 1)
    until(lambda: mouse.rgb(352, 190) == "14713e", "backdrop dismisses menu")
    mouse.at(340, 180, 3)
    until(lambda: mouse.rgb(352, 190) != "14713e", "second native menu")
    mouse.at(380, 192, 1)
    until(lambda: b.json("status")["url"].endswith("/menu"), "native menu command")
    assert b.json("status")["active_tabid"] == tab
    print("PASS real menu, outside dismissal and native link command", flush=True)


def run(options):
    with pages() as server:
        url = f"http://127.0.0.1:{server.server_port}"
        with launch(options.binary, state=session(url, options.count),
                    switches=[f"--force-device-scale-factor={options.scale}"]) as b:
            until(lambda: server.states.get("/entry-0"), "active tab")
            root = b.json("sidebar")
            assert root["visible"] and root["selected_id"] == 100, root["selected_id"]
            assert [r["kind"] for r in root["rows"][:4]] == [
                "section_label", "entry", "entry", "separator"]
            assert root["rows"][1]["text"] == "  📁 Programming/ 4", root["rows"][1]
            assert root["rows"][2]["active"] and root["rows"][2]["pinned"]
            assert b.js(100, "document.title='Hidden in plain sight'; true")
            until(lambda: b.json("status")["title"] == "Hidden in plain sight", "title")
            search = b.json("sidebar-search", "forward", "in PLAIN")
            assert [r["item_id"] for r in search["rows"] if r["kind"] == "entry"] == [100]
            b.json("sidebar-search", "clear")
            deep = b.json("sidebar-select", "tab", 100 + options.count - 5)
            assert deep["scroll_offset"] > 0
            navigate(b, options.samples)
            if options.keys_only:
                return
            b.json("sidebar-select", "tab", 100)
            mouse = Mouse(b, options.scale)
            try:
                if not options.menu_only:
                    # The long jump leaves the selected tab at the top.
                    # Scroll the pinned section back into the viewport before
                    # using absolute row coordinates. A separator can hover too.
                    offset = b.json("sidebar")["scroll_offset"]
                    assert 0 <= offset <= 2, offset
                    for _ in range(offset):
                        mouse.at(100, 36, 4)
                    until(lambda: b.json("sidebar")["scroll_offset"] == 0,
                          "restore pinned rows via wheel")
                    mouse.at(100, 36)
                    until(lambda: mouse.rgb(2, 37) == "0f193c", "hovered folder")
                    mouse.at(100, 36, 1)
                    until(lambda: b.json("sidebar")["current_folder_id"] == 1, "folder press")
                    sub = b.json("sidebar")
                    assert sub["rows"][0]["text"] == " Programming/"
                    assert sub["rows"][1]["item_type"] == "parent"
                    assert sub["rows"][2]["text"].endswith("Nested/ 1")
                    mouse.at(48, 36, 1)
                    until(lambda: b.json("sidebar")["current_folder_id"] == 0, "parent press")
                    mouse.at(36, 108, 1)
                    until(lambda: b.json("status")["active_tabid"] == 101, "activate second tab")
                    until(lambda: server.states.get("/entry-1"), "activate restored tab")
                    before = b.json("sidebar")["scroll_offset"]
                    mouse.at(36, 108, 5)
                    until(lambda: b.json("sidebar")["scroll_offset"] > before, "wheel down")
                    mouse.at(36, 108, 4)
                    until(lambda: b.json("sidebar")["scroll_offset"] == before, "wheel up")
                    print("PASS pinned and nested rows, title search, hover, press and wheel", flush=True)
                verify_menu(b, mouse)
            finally:
                mouse.x.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--count", type=int, default=1024)
    parser.add_argument("--samples", type=int, default=3)
    parser.add_argument("--scale", type=float, default=1)
    parser.add_argument("--keys-only", action="store_true")
    parser.add_argument("--menu-only", action="store_true")
    run(parser.parse_args())
