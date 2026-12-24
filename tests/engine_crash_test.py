#!/usr/bin/env python3
"""A page whose renderer dies says so, and a reload brings it back.

- The tab reports `crashed` until a new page or an error page takes over. A
  dead cross-site frame does not count: its page goes on around it.
- A reload sent just after the renderer died, before the browser knows, still
  happens. It happens once: a page that dies again stays down.
- A tab that dies and recovers in the background, with an activity lease, leaves
  the visible page and its keyboard focus alone.
- On Linux: the notice covers the page, `r` works on it from every mode, and
  keys reach the page again afterwards.
- On Linux: a crash prints a stack that names libcef and the offsets in it, and
  no process keeps the files of its libraries open for that.

Linux: python3 tests/engine_crash_test.py build-ci/Release/vimbrowser
macOS: python3 tests/engine_crash_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
"""

import argparse
from contextlib import contextmanager, suppress
import json
import os
import re
import signal
import time
import traceback

from engine_frames_test import frame_js, site, wait_page
from engine_harness import MAC, launch, until
from engine_pending_test import busy_renderer, works
from engine_popup_race_test import Pages

BACKGROUND = (0, 5, 15)  # theme::kAppBg
HANG = "setTimeout(() => { for (;;); }); true"


def crashed(b, tab):
    return next(t["crashed"] for t in b.json("tabs")["tabs"] if t["id"] == tab)


def busy_page(b, cdp, tab):
    """Mark the document, keep its renderer busy and return the process."""
    assert b.js(tab, "window.old = true; " + HANG)
    return busy_renderer(cdp)


def kill(b, cdp, tab):
    os.kill(busy_page(b, cdp, tab), signal.SIGKILL)
    until(lambda: crashed(b, tab), "crashed tab")


def back(b, tab):
    """A new document, not the one from before the crash."""
    def ready():
        return not crashed(b, tab) and works(b, tab) and b.js(tab, "!window.old")
    until(ready, "page after the crash")


@contextmanager
def opened(binary, path="/first"):
    with site() as port, launch(binary, url=f"http://127.0.0.1:{port}{path}") as b, \
            Pages(b) as cdp:
        tab = b.json("tabs")["active_tabid"]
        wait_page(b, tab, path)
        yield b, cdp, tab, port


def state(binary):
    with opened(binary) as (b, cdp, tab, port):
        other = b.json("open-background-tab", f"http://localhost:{port}/other")["tabs"][-1]["id"]
        wait_page(b, other, "/other")
        assert b.json("status")["crashed"] is False
        assert not crashed(b, tab) and not crashed(b, other)
        kill(b, cdp, tab)
        assert b.json("status")["crashed"] is True
        assert not crashed(b, other)
        until(lambda: not next(t for t in b.json("tabs")["tabs"] if t["id"] == tab)["loading"],
              "crashed tab at rest")
        b.ipc("reload", tab)
        back(b, tab)
        assert b.json("status")["crashed"] is False
        # Any navigation replaces a crashed page, not only a reload.
        kill(b, cdp, tab)
        b.ipc("open", tab, f"http://127.0.0.1:{port}/next")
        back(b, tab)
        kill(b, cdp, tab)
        b.ipc("back", tab)
        back(b, tab)
        # A crashed tab closes like any other.
        kill(b, cdp, tab)
        b.ipc("tab-close", tab)
        until(lambda: b.json("tabs")["active_tabid"] == other, "remaining tab")
        assert b.json("status")["crashed"] is False


def error_page(binary):
    with launch(binary) as b, Pages(b) as cdp:
        tab = b.json("tabs")["active_tabid"]
        with site() as port:
            b.ipc("open", tab, f"http://127.0.0.1:{port}/first")
            wait_page(b, tab, "/first")
            kill(b, cdp, tab)
        b.ipc("reload", tab)
        until(lambda: not crashed(b, tab), "error page in place of the crashed one")


def early_reload(binary):
    with opened(binary) as (b, cdp, tab, _):
        for attempt in range(6):
            command = "reload-ignore-cache" if attempt % 2 else "reload"
            process = busy_page(b, cdp, tab)
            os.kill(process, signal.SIGKILL)
            b.ipc(command, tab)
            back(b, tab)
        # The new page took over, so the reload is not repeated for it.
        kill(b, cdp, tab)
        time.sleep(1)
        assert crashed(b, tab), "a page came back by itself"


def frame(binary):
    with opened(binary, "/home") as (b, cdp, tab, _):
        def remote():
            return next((f["id"] for f in b.json("frame-tree", tab)["frames"]
                         if f["url"].endswith("/remote")), None)

        def renderers():
            return {p["id"] for p in cdp.call("SystemInfo.getProcessInfo")["processInfo"]}
        assert frame_js(b, tab, until(remote, "cross-site frame"), HANG)
        process = busy_renderer(cdp)
        os.kill(process, signal.SIGKILL)
        until(lambda: process not in renderers(), "dead frame renderer")
        time.sleep(0.5)
        assert not crashed(b, tab)
        assert b.js(tab, "document.getElementById('content').textContent.length > 0")
        assert b.js(tab, "document.getElementsByName('remote').length") == 1
        b.ipc("reload", tab)
        until(lambda: works(b, tab) and remote(), "frame after a reload")


def background(binary):
    with opened(binary) as (b, cdp, tab, port):
        other = b.json("open-background-tab", f"http://localhost:{port}/other")["tabs"][-1]["id"]
        wait_page(b, other, "/other")

        def untouched(typed):
            tabs = b.json("tabs")
            assert tabs["active_tabid"] == tabs["visible_tabid"] == tab, tabs
            assert b.json("status")["crashed"] is False
            if MAC:
                return
            keys.press(window, "x")
            until(lambda: b.js(tab, "document.getElementById('text').value") == typed,
                  f"{typed} typed into the visible page")

        def check():
            assert b.js(tab, "document.getElementById('text').focus(); true")
            if not MAC:
                if b.json("status")["mode"] != "INSERT":
                    keys.press(window, "i")
                until(lambda: b.json("status")["mode"] == "INSERT", "insert mode")
            untouched("x")
            for typed in ("xx", "xxxx"):
                b.ipc("tab-activity", other, 60000)
                kill(b, cdp, other)
                untouched(typed)
                b.ipc("reload", other)
                back(b, other)
                untouched(typed + "x")
            # Selecting a crashed tab shows it. Leaving it shows the other page.
            kill(b, cdp, other)
            b.ipc("tab-focus", other)
            until(lambda: b.json("status")["crashed"], "crashed tab selected")
            b.ipc("tab-focus", tab)
            until(lambda: not b.json("status")["crashed"], "live tab selected")

        if MAC:
            check()
            return
        with keyboard(b) as (keys, window):
            check()


def stack(binary):
    import psutil

    def libraries(process):
        fds = f"/proc/{process}/fd"
        files = []
        for fd in os.listdir(fds):
            with suppress(FileNotFoundError):  # Closed since it was listed.
                files.append(os.readlink(f"{fds}/{fd}"))
        assert files, process
        return [file for file in files if re.search(r"\.so(\.|$)", file)]

    with opened(binary) as (b, cdp, tab, _):
        root = psutil.Process(b.process.pid)
        processes = [root, *root.children(recursive=True)]
        assert len(processes) > 3, processes
        held = {p.pid: libraries(p.pid) for p in processes}
        assert not any(held.values()), held

        log = b.profile / "browser.log"
        start = log.stat().st_size
        os.kill(busy_page(b, cdp, tab), signal.SIGABRT)
        until(lambda: crashed(b, tab), "crashed tab")
        printed = log.read_bytes()[start:].decode(errors="replace")
        assert "Received signal 6" in printed, printed[-2000:]
        frames = re.findall(r"^#\d+ 0x\w+ \(\S*/libcef\.so\+0x\w+\)$", printed, re.M)
        assert len(frames) > 3, printed[-2000:]


@contextmanager
def keyboard(b):
    from engine_dialog import Input
    from engine_popup_test import native_windows
    with Input(b) as keys, native_windows(b) as windows:
        window, = until(windows, "native window")
        keys.focus(window)
        yield keys, window


def notice(binary):
    """What the user sees and types, on the harness's own display."""
    from PIL import Image, ImageChops
    with opened(binary) as (b, cdp, tab, _), keyboard(b) as (keys, window):
        x, y, width, height = json.loads(
            b.js(tab, "JSON.stringify([screenX, screenY, innerWidth, innerHeight])"))
        # The mode and frame rate indicators sit in the top right corner.
        middle = (x, y + height // 4, x + width, y + height - height // 4)

        def ink():
            """Where the page area differs from the plain background."""
            shown = keys.shot().crop(middle)
            plain = Image.new("RGB", shown.size, BACKGROUND)
            return ImageChops.difference(shown, plain).getbbox(), shown.size

        def one_centred_line():
            box, size = ink()
            return box and box[3] - box[1] < 20 and box[2] - box[0] < 200 and \
                abs(box[0] + box[2] - size[0]) < 12 and abs(box[1] + box[3] - size[1]) < 24

        def mode(wanted):
            until(lambda: b.json("status")["mode"] == wanted, f"{wanted} mode")

        def page_shown(why):
            assert b.js(tab, "document.documentElement.style.background = 'white'; true")

            def white():
                shown = keys.shot().crop(middle)
                return shown.getpixel((shown.width - 30, 10)) == (255, 255, 255)
            until(white, why)

        page_shown("page on the screen")
        # From website mode, with a command opened and closed on the notice first.
        kill(b, cdp, tab)
        until(one_centred_line, "notice")
        keys.press(window, "f")  # Hints would swallow every key from here on.
        keys.press(window, "Shift+semicolon")
        mode("CMD-I")
        keys.press(window, "Escape")
        mode("WEBSITE")
        until(one_centred_line, "notice after a command")
        keys.press(window, "r")
        back(b, tab)
        page_shown("page after r")

        # From insert mode.
        keys.press(window, "i")
        mode("INSERT")
        kill(b, cdp, tab)
        until(one_centred_line, "notice in insert mode")
        keys.press(window, "r")
        back(b, tab)

        # The command, from a command line that was open when the page died.
        page_shown("page after r in insert mode")
        process = busy_page(b, cdp, tab)
        keys.press(window, "Shift+semicolon")
        mode("CMD-I")
        os.kill(process, signal.SIGKILL)
        until(lambda: crashed(b, tab), "crash behind a command")
        for key in ("r", "e", "l", "o", "a", "d", "Return"):
            keys.press(window, key)
        back(b, tab)
        page_shown("page after :reload")

        # The page has the keyboard again.
        assert b.js(tab, "document.getElementById('text').focus(); true")
        if b.json("status")["mode"] != "INSERT":
            keys.press(window, "i")
        mode("INSERT")
        keys.press(window, "x")
        until(lambda: b.js(tab, "document.getElementById('text').value") == "x", "typed text")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    failed = []
    # One after the other: each finds its renderer by its use of the CPU.
    for check in (state, error_page, early_reload, frame, background,
                  *(() if MAC else (notice, stack))):
        try:
            check(binary)
            print(f"PASS {check.__name__}", flush=True)
        except Exception:
            print(f"FAIL {check.__name__}\n{traceback.format_exc()}", flush=True)
            failed.append(check.__name__)
    if failed:
        raise SystemExit("FAILED: " + ", ".join(failed))
    print("PASS crashed pages", flush=True)


if __name__ == "__main__":
    main()
