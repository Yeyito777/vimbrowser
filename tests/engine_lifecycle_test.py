#!/usr/bin/env python3
"""Verify IPC activity and capture with real isolated renderer and compositor processes.

Linux: python3 tests/engine_lifecycle_test.py build-ci/Release/vimbrowser
Requires Xvfb, python3-pil, python3-websocket and python3-psutil.
Use --baseline on the old build to record its debugger attachment count.
"""
import argparse
import base64
from contextlib import contextmanager
import http.server
import io
import json
import statistics
import threading
import time
import urllib.parse

from PIL import Image, ImageCms

from engine_harness import MAC, launch, until


class Pages(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        size = int(self.headers["Content-Length"])
        status = json.loads(self.rfile.read(size))
        self.server.states[self.path] = status
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        frame = ""
        if path == "/work":
            frame = f'<iframe src="http://localhost:{self.server.server_port}/child"></iframe>'
        bg = "#16ac35" if path == "/owner" else "#c91743"
        page = f"""<!doctype html><title>Fixture</title>
        <style>body {{background: {bg};}} iframe {{width:200px;height:100px;}}</style>
        <input id="field"><span id="counter"></span>{frame}
        <script>
        const report = () => fetch(location.pathname, {{method:"POST",
            body:JSON.stringify({{n,visible:document.visibilityState,focus:document.hasFocus()}})
        }});
        let n=0;
        function tick() {{ n++; requestAnimationFrame(tick); }}
        requestAnimationFrame(tick);
        setInterval(report, 180);
        document.addEventListener("visibilitychange",report);
        window.addEventListener("focus",report);
        window.addEventListener("blur",report);
        window.saved = {{value:0}};
        </script>""".encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(page)))
        self.end_headers()
        self.wfile.write(page)


@contextmanager
def pages():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pages) as server:
        server.states = {}
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


def snapshot(browser, tab_id, color):
    start = time.monotonic()
    response = browser.json("screenshot", tab_id)
    elapsed = (time.monotonic() - start) * 1000
    assert response["tabid"] == tab_id and response["mime_type"] == "image/png"
    assert response["encoding"] == "base64"
    image = Image.open(io.BytesIO(base64.b64decode(response["data"], validate=True)))
    assert image.width > 300 and image.height > 150, image.size
    image = image.convert("RGB")
    # macOS captures use the display's color space and embed its profile.
    if profile := image.info.get("icc_profile"):
        image = ImageCms.profileToProfile(image, io.BytesIO(profile),
                                          ImageCms.createProfile("sRGB"))
    center = image.getpixel((image.width // 2, image.height // 2))
    assert all(abs(a-b) <= 2 for a, b in zip(center, color)), (tab_id, center, color)
    return elapsed


def run(args):
    with pages() as server:
        url = f"http://127.0.0.1:{server.server_port}"
        states = server.states
        owner_state = ("active=0\nnext_tab_id=5000\nshader=off\n"
                       f"tab={url}/owner\ntab_id=12\n" +
                       "".join(f"tab={url}/lazy{i}\ntab_id={100+i}\n"
                               for i in range(300)))
        with launch(args.binary, state=owner_state) as b:
            if MAC:
                # A never-shown window also hides the selected tab on macOS.
                b.ipc("tab-activity", 12, 60000)
            until(lambda: states.get("/owner", {}).get("n", 0) > 2, "initial frame")
            def check_owner():
                info = b.json("tabs")
                assert info["active_tabid"] == info["visible_tabid"] == 12
                assert not b.json("diagnose-tab", 105)["browser_present"]

            check_owner()
            assert len(b.json("tabs")["tabs"]) == 301
            assert not any(p.startswith("/lazy") for p in states)
            results = dict(ipc_ms=b.start_ms, lazy_restore=b.memory())
            assert b.js(12, "field.focus(); field.value='owner'; field.value") == "owner"
            work = b.json("open-background-tab", url+"/work")["tabs"][-1]["id"]
            assert work == 5000
            until(lambda: all(states.get(p, {}).get("n", 0) > 3 for p in ("/work", "/child")),
                  "background rAF including cross-site child")
            assert states["/work"]["visible"] == states["/child"]["visible"] == "visible"
            assert b.js(work, "document.hasFocus()") is True
            tree = b.json("frame-tree", work)
            assert any(f["out_of_process"] and f["url"].endswith("/child")
                       for f in tree["frames"]), tree
            assert b.js(work, "saved.value=42") == 42
            check_owner()
            snapshot(b, 12, (22, 172, 53))
            samples = [snapshot(b, work, (201, 23, 67)) for _ in range(5)]
            results["median_bg_capture_ms"] = round(statistics.median(samples), 2)
            captured = [t for t in b.browser_cdp("Target.getTargets")["targetInfos"]
                        if t["url"] in (url+"/work", url+"/owner")]
            assert len(captured) == 2, captured
            results["attached_after_ipc"] = sum(t["attached"] for t in captured)
            if not args.baseline:
                assert not results["attached_after_ipc"], captured
            assert b.js(12, "field.value") == "owner"
            b.ipc("tab-activity", work, 250)
            # Observe passively. A JS request would renew the activity lease.
            until(lambda: all(states[p]["visible"] == "hidden" for p in ("/work", "/child")),
                  "activity expiry")
            assert not states["/work"]["focus"]
            frames = states["/work"]["n"]
            b.ipc("tab-activity", work, 3000)
            until(lambda: states["/work"]["n"] > frames + 2, "resumed animation")
            assert b.js(work, "saved.value") == 42
            # Navigate while leased. In a new process, visibility and focus
            # must be initialized without an extra JS command after commit.
            b.ipc("open", work, f"http://localhost:{server.server_port}/next")
            until(lambda: states.get("/next", {}).get("n", 0) > 2 and
                  states["/next"]["focus"], "activity after process swap")
            b.ipc("tab-activity", work, 0)
            until(lambda: states["/next"]["visible"] == "hidden", "explicit release")
            check_owner()
            b.ipc("tab-close", work)
            check_owner()

            loaded = []
            for i in range(args.tabs):
                tab_id = b.json("open-background-tab", f"{url}/loaded{i}")["tabs"][-1]["id"]
                loaded.append(tab_id)
                until(lambda: states.get(f"/loaded{i}", {}).get("n", 0) > 0,
                      f"first paint for loaded{i}")
                b.ipc("tab-activity", tab_id, 0)
            until(lambda: all(states[f"/loaded{i}"]["visible"] == "hidden"
                              for i in range(args.tabs)), "all background tabs idle")
            check_owner()
            targets = b.browser_cdp("Target.getTargets")["targetInfos"]
            pages_seen = [t for t in targets if t["url"].startswith(url+"/loaded")]
            assert len(pages_seen) == args.tabs, pages_seen
            results["background_tabs"] = args.tabs
            results["attached_background_targets"] = sum(t["attached"] for t in pages_seen)
            results["idle"] = b.memory()
            assert not any(p.startswith("/lazy") for p in states)
            print(json.dumps(results, sort_keys=True))
            if not args.baseline:
                assert not results["attached_background_targets"], "IPC attached a debugger"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--tabs", type=int, default=8)
    run(parser.parse_args())
