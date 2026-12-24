#!/usr/bin/env python3
"""Stop, reload, leave and close a tab while its PDF is still arriving.

The site drips the PDF, so every step happens with the viewer open and the
document incomplete. The PDF process's own frame is one CEF never tracks, and
ending its load must not disturb the browser. A whole PDF must open afterwards.

python3 tests/engine_pdf_load_test.py build-ci/Release/vimbrowser
"""

import argparse
from contextlib import contextmanager
import http.server
import json
import threading

from engine_frames_test import frame_js
from engine_harness import launch, until

VIEWER = "chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai/index.html"
STREAM = "window.viewer?.browserApi?.getStreamInfo().originalUrl"


def make_pdf():
    text = b"BT /F1 26 Tf 72 700 Td (Slowly) Tj ET"
    objects = [
        b"<</Type/Catalog/Pages 2 0 R>>",
        b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
        b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R"
        b"/Resources<</Font<</F1 5 0 R>>>>>>",
        b"<</Length %d>>stream\n" % len(text) + text + b"\nendstream",
        b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>",
        # Unreferenced, so that there is something left to drip.
        b"<</Length 200000>>stream\n" + b"x" * 200000 + b"\nendstream",
    ]
    data = bytearray(b"%PDF-1.7\n")
    offsets = []
    for i, body in enumerate(objects, 1):
        offsets.append(len(data))
        data += b"%d 0 obj\n" % i + body + b"\nendobj\n"
    xref = len(data)
    data += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1)
    data += b"".join(b"%010d 00000 n \n" % o for o in offsets)
    data += b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (
        len(objects) + 1, xref)
    return bytes(data)


PDF = make_pdf()


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        pdf = self.path.startswith(("/slow", "/whole"))
        body = PDF if pdf else b"<!doctype html><title>page</title>"
        self.send_response(200)
        self.send_header("Content-Type", "application/pdf" if pdf else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            if not self.path.startswith("/slow"):
                self.wfile.write(body)
                return
            # 512 bytes every 50 ms takes 20 s, longer than any step below.
            for i in range(0, len(body), 512):
                self.wfile.write(body[i:i + 512])
                if self.server.stopping.wait(0.05):
                    return
        except (BrokenPipeError, ConnectionResetError):
            pass  # The browser dropped the request, as most steps intend.


@contextmanager
def site():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.stopping = threading.Event()
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}"
        finally:
            server.stopping.set()
            server.shutdown()
            thread.join()


def viewer(browser, tab, url):
    """The viewer frame showing url, which is there before the PDF is."""
    for frame in browser.json("frame-tree", tab)["frames"]:
        if frame["url"] != VIEWER:
            continue
        try:
            if frame_js(browser, tab, frame["id"], STREAM) == url:
                return frame["id"]
        except (RuntimeError, AssertionError, KeyError, ValueError):
            pass  # Replaced while asking.
    return None


def progress(browser, tab, url):
    frame = viewer(browser, tab, url)
    if frame is None:
        return None
    try:
        return frame_js(browser, tab, frame, "window.viewer?.loadProgress_")
    except (RuntimeError, AssertionError, KeyError, ValueError):
        return None


def fresh(browser, tab, url):
    frame = viewer(browser, tab, url)
    try:
        return frame and frame_js(browser, tab, frame, "!window.old")
    except (RuntimeError, AssertionError, KeyError, ValueError):
        return None


def open_slow(browser, tab, url):
    browser.ipc("open", tab, url)
    until(lambda: viewer(browser, tab, url), f"viewer for {url}")
    assert progress(browser, tab, url) != 100, "the PDF was not slow"


def path(browser, tab):
    try:
        return browser.js(tab, "location.pathname")
    except RuntimeError as error:
        if "frame disconnected" in str(error):  # Asked while the page changed.
            return None
        raise


def run(binary, rounds):
    with site() as base, launch(binary, url=base + "/page") as browser:
        keep = browser.json("tabs")["active_tabid"]

        def new_tab():
            before = {t["id"] for t in browser.json("tabs")["tabs"]}
            browser.ipc("open-focus-tab", base + "/page")
            return until(lambda: next((t["id"] for t in browser.json("tabs")["tabs"]
                                       if t["id"] not in before), None), "new tab")

        for i in range(rounds):
            tab = new_tab()
            slow = f"{base}/slow{i}.pdf"
            open_slow(browser, tab, slow)
            browser.ipc("stop", tab)
            old = viewer(browser, tab, slow)
            assert old and frame_js(browser, tab, old, "window.old = true")
            browser.ipc("reload", tab)
            until(lambda: fresh(browser, tab, slow), "new viewer after a reload")
            browser.ipc("reload", tab)  # Without waiting for the viewer.
            browser.ipc("stop", tab)
            browser.ipc("open", tab, base + "/page")
            until(lambda: path(browser, tab) == "/page", "page after a slow PDF")
            open_slow(browser, tab, slow + "?close")
            browser.ipc("tab-delete", tab)
            until(lambda: all(t["id"] != tab for t in browser.json("tabs")["tabs"]), "tab closed")
            print(f"PASS round {i + 1}: stop, reload, leave and close during a slow PDF", flush=True)

        whole = base + "/whole.pdf"
        browser.ipc("open", keep, whole)
        until(lambda: progress(browser, keep, whole) == 100, "a whole PDF afterwards")
        print("PASS a whole PDF opens afterwards", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--rounds", type=int, default=3)
    args = parser.parse_args()
    run(args.binary, args.rounds)


if __name__ == "__main__":
    main()
