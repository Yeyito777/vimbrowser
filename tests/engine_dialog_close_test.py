#!/usr/bin/env python3
"""Close, leave or kill a tab while a dialog is open in it.

The dialog belongs to the tab and points at objects that go away with it. The
browser has to survive, take the dialog away and keep its other tab.

Linux: python3 tests/engine_dialog_close_test.py RELEASE/vimbrowser
macOS: python3 tests/engine_dialog_close_test.py \\
  Release/vimbrowser.app/Contents/MacOS/vimbrowser
Builds before the fix crash when the tab closes, by key or over IPC: the closed
dialog was deleted a moment later and still used the dialog host of its tab.
Whether that crashed depended on what the freed memory held by then, so the
test has the C library overwrite memory when it is freed.
On macOS the window stays hidden, so a dialog is seen as one more window of the
browser, and keys and clicks go through the IPC commands for them.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, nullcontext
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
import signal
import threading

from engine_frames_test import click_button
from engine_harness import MAC, BrowserExited, launch, until

if MAC:
    import ctypes
    import plistlib
else:
    from PIL import ImageChops

    from engine_dialog import Input
    from engine_popup_test import native_windows

ROUNDS = 3


def mac_windows(pid):
    """Numbers of the windows of a process, hidden ones too."""
    graphics = ctypes.CDLL("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics")
    core = ctypes.CDLL("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation")
    pointer = ctypes.c_void_p
    graphics.CGWindowListCopyWindowInfo.restype = pointer
    core.CFPropertyListCreateData.restype = pointer
    core.CFPropertyListCreateData.argtypes = [pointer, pointer, ctypes.c_long,
                                              ctypes.c_ulong, pointer]
    core.CFDataGetBytePtr.restype = pointer
    core.CFDataGetBytePtr.argtypes = core.CFDataGetLength.argtypes = [pointer]
    core.CFDataGetLength.restype = ctypes.c_long
    core.CFRelease.argtypes = [pointer]
    windows = graphics.CGWindowListCopyWindowInfo(0, 0)
    data = core.CFPropertyListCreateData(None, windows, 100, 0, None)  # XML.
    listed = plistlib.loads(ctypes.string_at(core.CFDataGetBytePtr(data),
                                             core.CFDataGetLength(data)))
    core.CFRelease(data)
    core.CFRelease(windows)
    return {w["kCGWindowNumber"] for w in listed if w["kCGWindowOwnerPID"] == pid
            and w["kCGWindowBounds"]["Width"] >= 200 and w["kCGWindowBounds"]["Height"] >= 80}


def pdf():
    """A PDF that shows an alert as soon as it opens."""
    objects = (b"<</Type/Catalog/Pages 2 0 R/OpenAction 4 0 R>>",
               b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
               b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 300]>>",
               b"<</S/JavaScript/JS(app.alert('from the document');)>>")
    data, offsets = b"%PDF-1.7\n", []
    for i, body in enumerate(objects, 1):
        offsets.append(len(data))
        data += b"%d 0 obj\n%s\nendobj\n" % (i, body)
    return (data + b"xref\n0 5\n0000000000 65535 f \n"
            + b"".join(b"%010d 00000 n \n" % o for o in offsets)
            + b"trailer\n<</Size 5/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % len(data))


def html(script=""):
    return ("text/html", b"<!doctype html><title>plain</title>"
            b"<body bgcolor=black text=gray style='min-height:90vh'>plain"
            b"<script>%s</script>" % script.encode())


PLAIN = html()
# What opens each dialog. They reach the dialog host in different ways.
PAGES = {
    "/alert": html("alert('open')"),
    "/login": None,
    "/pdf": ("application/pdf", pdf()),
    # Opens its dialog on a click, without which the page may not object to
    # being left. The shell never asks about that, dialog or not.
    "/beforeunload": html("""onbeforeunload = e => { e.preventDefault(); return 'stay'; };
        onclick = () => alert('open');"""),
}


@contextmanager
def server():
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            page = PAGES.get(self.path, PLAIN)
            kind, body = page or ("text/html", b"")
            self.send_response(200 if page else 401)
            if not page:
                self.send_header("WWW-Authenticate", 'Basic realm="test"')
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def log_message(self, *_):
            pass

    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    try:
        yield httpd.server_port
    finally:
        httpd.shutdown()
        httpd.server_close()


class Tabs:
    def __init__(self, b, native, window, port):
        self.b, self.native, self.window = b, native, window
        self.here, self.other = f"http://127.0.0.1:{port}", f"http://localhost:{port}"
        self.first = b.json("tabs")["active_tabid"]
        self.loaded(self.first, "/plain")
        if MAC:
            self.plain = mac_windows(b.process.pid)
        until(lambda: not self.shown(), "black page")

    def ids(self):
        return [t["id"] for t in self.b.json("tabs")["tabs"]]

    def loaded(self, tab, path):
        def ready():
            try:
                return self.b.js(tab, f"""document.readyState === 'complete' &&
                    location.pathname === '{path}'""")
            except RuntimeError as error:
                if isinstance(error, BrowserExited):
                    raise
                return False  # Asked while one page replaces another.
        until(ready, f"page {path}")

    def shown(self):
        """The pages and the PDF viewer are dark, the dialogs nearly white."""
        if MAC:
            return bool(mac_windows(self.b.process.pid) - self.plain)
        r, g, b = self.native.shot().split()
        low = ImageChops.darker(ImageChops.darker(r, g), b)
        return sum(low.histogram()[236:]) > 20000

    def open(self, path):
        """A new active tab with its dialog open, on another site than the first."""
        before = set(self.ids())
        self.b.ipc("open-focus-tab", self.other + path)
        tab, = set(self.ids()) - before
        if path == "/beforeunload":
            self.loaded(tab, path)
            # A page drops clicks that arrive before its first paint.
            assert self.b.js(tab, """requestAnimationFrame(() => requestAnimationFrame(
                () => { window.painted = true; })); true""")
            until(lambda: self.b.js(tab, "!!window.painted"), "painted page")
            if MAC:
                try:
                    click_button(self.b, tab, self.b.json("frame-tree", tab))
                except AssertionError as error:
                    # The alert opens before the page can report the click.
                    if "dispatch_failed" not in str(error):
                        raise
            else:
                left, top, right, bottom = self.native.bounds(self.window)
                self.native.click(self.window, (left + 2 * right) // 3, (top + 3 * bottom) // 4)
        until(self.shown, f"dialog of {path}")
        return tab

    def alone(self):
        """Only the first tab is left. Tasks of the closed dialog have run too."""
        until(lambda: self.ids() == [self.first], "one tab left")
        until(lambda: not self.shown(), "dialog gone with its tab")
        for _ in range(3):
            assert self.b.js(self.first, "1 + 1") == 2


def close_ipc(tabs, path):
    for _ in range(ROUNDS):
        tabs.b.ipc("tab-delete", tabs.open(path))
        tabs.alone()


def close_key(tabs, path):
    """`d`, which closes the tab even while its dialog is open."""
    # Return in a login field would send it, but `d` there is only a letter.
    # Click the tab in the sidebar first, where `d` deletes it.
    for _ in range(ROUNDS):
        tabs.open(path)
        if MAC:
            if path == "/login":
                tabs.b.ipc("sidebar-focus", "sidebar")
            tabs.b.ipc("key", "d")
            tabs.alone()
            continue
        if path == "/login":
            left, top, _, _ = tabs.native.bounds(tabs.window)
            tabs.native.click(tabs.window, left + 60, top + 43)
            until(lambda: tabs.b.json("status")["mode"] == "SIDEBAR", "sidebar focus")
        tabs.native.press(tabs.window, "d")
        tabs.alone()


def navigate(tabs, path):
    """Leave for the same site, which keeps the dialog's tab, and for another."""
    for target in (tabs.other, tabs.here):
        tab = tabs.open(path)
        tabs.b.ipc("open", tab, target + "/left")
        tabs.loaded(tab, "/left")
        until(lambda: not tabs.shown(), "dialog gone with its page")
        tabs.b.ipc("tab-delete", tab)
        tabs.alone()


def kill(tabs, path):
    """The page's process dies under the dialog. Then the tab closes."""
    for _ in range(ROUNDS):
        tab = tabs.open(path)
        def renderers():
            info = tabs.b.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
            return {p["id"] for p in info if p["type"] == "renderer"}

        doomed = renderers()
        assert doomed
        for process in doomed:
            os.kill(process, signal.SIGKILL)
        until(lambda: not doomed & renderers(), "killed renderers")
        tabs.b.ipc("tab-delete", tab)
        until(lambda: tabs.ids() == [tabs.first], "one tab left")
        tabs.b.ipc("reload", tabs.first)
        tabs.loaded(tabs.first, "/plain")
        tabs.alone()


def close_window(tabs, path):
    tabs.open(path)
    tabs.b.close_window()  # Fails on any exit code but 0.


WAYS = (close_ipc, close_key, navigate, kill, close_window)


def check(binary, port, path, way):
    name = f"{way.__name__} {path}"
    try:
        with launch(binary, url=f"http://127.0.0.1:{port}/plain") as b, \
                (nullcontext() if MAC else Input(b)) as native, \
                (nullcontext() if MAC else native_windows(b)) as windows:
            window, = (None,) if MAC else until(windows, "native window")
            way(Tabs(b, native, window, port), path)
    except Exception as error:
        print("FAIL", name, type(error).__name__, error, flush=True)
        return False
    print("PASS", name, flush=True)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    os.environ["MALLOC_PERTURB_"] = "85"
    with server() as port, ThreadPoolExecutor(5) as pool:
        done = list(pool.map(lambda case: check(binary, port, *case),
                             [(path, way) for path in PAGES for way in WAYS]))
    if not all(done):
        raise SystemExit(f"{done.count(False)} of {len(done)} failed")


if __name__ == "__main__":
    main()
