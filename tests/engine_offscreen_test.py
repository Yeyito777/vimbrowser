#!/usr/bin/env python3
"""Check that an activity lease draws a macOS window that is not on screen.

macOS: python3 tests/engine_offscreen_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
Requires websocket-client. The window is never shown. Draws are counted in
viz, so the test also sees a compositor that keeps working for no one.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import http.server
import json
import sys
import threading
import time
import urllib.request

import websocket

from engine_harness import launch, until

SECONDS = 2


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        self.server.frames[self.path] = json.loads(
            self.rfile.read(int(self.headers["Content-Length"])))
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        # Every frame changes a pixel. A frame that is never drawn stops the
        # next one, which a counter alone does not show.
        page = b"""<!doctype html><title>Paint</title><body><script>
        let n = 0;
        function tick() {
          document.body.style.background = `rgb(${++n % 200}, 90, 30)`;
          requestAnimationFrame(tick);
        }
        requestAnimationFrame(tick);
        setInterval(() => fetch(location.pathname, {method: "POST", body: n}), 100);
        </script>"""
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(page)))
        self.end_headers()
        self.wfile.write(page)


def draws(browser):
    """Count the frames viz draws in SECONDS, for all windows."""
    with urllib.request.urlopen(
            f"http://127.0.0.1:{browser.port}/json/version", timeout=5) as r:
        address = json.load(r)["webSocketDebuggerUrl"]
    sock = websocket.create_connection(address, timeout=15, suppress_origin=True)
    try:
        def send(number, method, **params):
            sock.send(json.dumps(dict(id=number, method=method, params=params)))

        send(1, "Tracing.start", transferMode="ReportEvents", categories="-*,viz")
        while json.loads(sock.recv()).get("id") != 1:
            pass
        time.sleep(SECONDS)
        send(2, "Tracing.end")
        count = 0
        while True:
            data = json.loads(sock.recv())
            if data.get("method") == "Tracing.dataCollected":
                count += sum(e["name"] == "Display::DrawAndSwap" and e["ph"] in "BX"
                             for e in data["params"]["value"])
            elif data.get("method") == "Tracing.tracingComplete":
                return count
    finally:
        sock.close()


def run(args):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        server.frames = {}
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        state = f"active=0\nnext_tab_id=50\nshader=off\ntab={url}/owner\ntab_id=12\n"
        with launch(args.binary, state=state) as b:
            def advance(path):
                before = server.frames.get(path, 0)
                time.sleep(SECONDS)
                return server.frames.get(path, 0) - before

            def painting(*paths):
                for path in paths:
                    count = advance(path)
                    assert count >= 10 * SECONDS, f"{path} stalled at {count} frames"

            def idle(why):
                time.sleep(1.5)  # Let the frames already under way finish.
                count = draws(b)
                assert count == 0, f"{count} draws {why}"

            def background(name):
                tab = b.json("open-background-tab", f"{url}/{name}")["tabs"][-1]["id"]
                until(lambda: server.frames.get(f"/{name}"), name)
                return tab

            def capture(tab):
                image = base64.b64decode(b.json("screenshot", tab)["data"], validate=True)
                assert image.startswith(b"\x89PNG"), image[:16]

            until(lambda: "Paint" in b.ipc("tabs"), "initial page")
            idle("in a hidden window without a lease")

            one, two = background("one"), background("two")
            painting("/one", "/two")
            drawn = draws(b)
            assert drawn >= 10 * SECONDS, f"{drawn} draws under two leases"

            with ThreadPoolExecutor(8) as pool:
                list(pool.map(capture, [one, two, 12] * 5))
            painting("/one", "/two")

            # Each lease holds the window. Only the last one lets it go.
            b.ipc("tab-activity", 12, 0)
            b.ipc("tab-activity", one, 0)
            painting("/two")
            b.ipc("tab-activity", two, 0)
            idle("after explicit release")
            assert advance("/two") == 0

            b.ipc("tab-activity", one, 300000)
            b.ipc("tab-activity", one, 300000)
            painting("/one")
            b.ipc("tab-activity", one, 500)
            idle("after expiry")

            # Capture again from rest, then let go while requests are pending.
            capture(two)
            with ThreadPoolExecutor(4) as pool:
                pending = [pool.submit(b.ipc, "screenshot", tab) for tab in (one, two) * 2]
                b.ipc("tab-close", two)
                for request in pending:
                    try:
                        request.result(timeout=35)
                    except RuntimeError as error:
                        assert "ERR" in str(error), error
            b.ipc("tab-activity", one, 0)
            idle("after a leased tab closed")

            three = background("three")
            painting("/three")
            b.ipc("tab-close", three)
            idle("after the only leased tab closed")

            background("four")
            painting("/four")
            b.close_window()
            print(f"PASS painting, captures, release, expiry and close; {drawn} draws in {SECONDS} s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    if sys.platform != "darwin":
        sys.exit("macOS only. Linux windows keep drawing until they close.")
    run(parser.parse_args())
