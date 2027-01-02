#!/usr/bin/env python3
"""The page shader must change what is painted and nothing that a page can read.

  python3 tests/engine_page_colors_test.py build-ci/Release/vimbrowser \\
      [--reference chrome] [--control build-old/Release/vimbrowser]

Reads the computed values of engine_page_colors.html, its animations and
transitions with the shader off, on, and switched on later. They must be the same.
--reference also compares them with stock Chromium. Then checks the pixels of
shaded boxes. --control compares whole screenshots with those of another build.
"""

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing, contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import subprocess
import tempfile
from threading import Thread
import time
import urllib.request

from PIL import Image, ImageChops

from engine_harness import launch, until

PAGE = Path(__file__).with_name("engine_page_colors.html").read_bytes()

LOADED = "document.readyState === 'complete' && location.protocol === 'http:'"

# As (style of the parent, style of the box, colours on the screen). The box is
# 90x40 at the left top of its parent, with text made of full blocks. There are
# enough copies for the engine to share styles between them.
COPIES = 10
BLOCK = "\N{FULL BLOCK}" * 2
PAINTED = [
    # background, text, border
    ("", "background:#fff;color:#000", ("00050f", "ffffff", None)),
    ("", "background:#804040;color:#804040;border:4px solid #0a0", ("391313", "e87d7d", "1d9bf0")),
    ("", "background:#408040;color:#1a2b3c", ("133913", "7db3e8", None)),
    ("", "background:#ddd;border:4px solid #0a0", ("090d35", "ffffff", "1d9bf0")),
    ("background:#111", "background:#ddd", ("090d35", "ffffff", None)),
    ("background:#804040", "background:#ddd", ("00050f", "ffffff", None)),
    ("background:#804040", "background:inherit;color:#a00", ("391313", "ff6666", None)),
    ("background:#804040;color:#408040", "", ("391313", "7de87d", None)),
    ("", "background:#804040;color:#000;animation:end 1s paused linear;animation-delay:-.5s",
     ("133913", "ffffff", None)),
]


@contextmanager
def serve(pages):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            page = pages.get(self.path, b"")
            self.send_response(200 if page else 404)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page)))
            self.end_headers()
            self.wfile.write(page)

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield f"http://127.0.0.1:{server.server_port}"
    finally:
        server.shutdown()


def read_all(evaluate, every_property=False):
    """A flat table of (check, item, property) to value."""
    table = {}
    for name in json.loads(evaluate("JSON.stringify(Object.keys(CHECKS))")):
        # In parts, as replies have a limit.
        size = evaluate(f"(window.part = JSON.stringify(CHECKS[{json.dumps(name)}]"
                        f"({json.dumps(every_property)}))).length")
        text = "".join(evaluate(f"part.slice({at}, {at + 200000})")
                       for at in range(0, size, 200000))
        for item, values in json.loads(text).items():
            table.update({(name, item, key): value for key, value in values.items()})
    return table


@contextmanager
def shell(binary, url, *switches):
    with launch(binary, url=url, switches=switches) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, LOADED), "the page")
        yield browser, tab


def shell_values(binary, url, *switches, toggle=False):
    with shell(binary, url, *switches) as (browser, tab):
        if toggle:
            read_all(lambda code: browser.js(tab, code))
            browser.ipc("shader", "on")
            time.sleep(.5)
        return read_all(lambda code: browser.js(tab, code), True)


def chrome_values(binary, url):
    """The same from another Chromium, over its debugging port."""
    import websocket
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        process = subprocess.Popen(
            [binary, "--headless=new", "--disable-gpu", "--remote-debugging-port=0",
             "--no-first-run", "--window-size=1280,800", f"--user-data-dir={profile}", url],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            found = Path(profile) / "DevToolsActivePort"
            port, *_ = until(lambda: found.exists() and found.read_text().split(), "Chromium", 25)

            def target():
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=5) as r:
                    return next((t["webSocketDebuggerUrl"] for t in json.load(r)
                                 if t["url"].startswith(url)), None)

            with closing(websocket.create_connection(until(target, "the page"), timeout=60,
                                                     suppress_origin=True)) as sock:
                def evaluate(code):
                    sock.send(json.dumps({"id": 1, "method": "Runtime.evaluate", "params": {
                        "expression": code, "returnByValue": True}}))
                    while (reply := json.loads(sock.recv())).get("id") != 1:
                        pass
                    result = reply["result"]
                    assert "exceptionDetails" not in result, result
                    return result["result"].get("value")

                until(lambda: evaluate(LOADED), "the page")
                return read_all(evaluate)
        finally:
            process.terminate()
            process.wait(timeout=10)


def differences(name, actual, expected, keys):
    return [f"{name}: {' / '.join(key)}: {actual.get(key)} != {expected.get(key)}"
            for key in keys if actual.get(key) != expected.get(key)]


def screenshot(browser, tab):
    data = base64.b64decode(browser.json("screenshot", tab)["data"])
    return Image.open(io.BytesIO(data)).convert("RGB")


def painted_page():
    boxes = "".join(
        f'<section style="{outer}"><div style="{inner}">{BLOCK}</div></section>'
        for outer, inner, _ in PAINTED for _ in range(COPIES))
    return f"""<!doctype html><meta charset=utf-8><style>
        body {{ margin: 0; width: {COPIES * 100}px; font: 20px/20px monospace }}
        section {{ float: left; width: 100px; height: 50px }}
        div {{ box-sizing: border-box; width: 90px; height: 40px; padding: 8px }}
        @keyframes end {{ from, to {{ background: #408040 }} }}
        </style>{boxes}""".encode()


def near(actual, expected):
    """Colours made from HSL may round either way."""
    wanted = bytes.fromhex(expected)
    return all(abs(a - b) <= 1 for a, b in zip(actual, wanted))


def painted(binary, url):
    with shell(binary, url, "--vimbrowser-shader=on") as (browser, tab):
        def errors():
            image, found = screenshot(browser, tab), []
            for index in range(len(PAINTED) * COPIES):
                outer, inner, wanted = PAINTED[index // COPIES]
                left, top = index % COPIES * 100, index // COPIES * 50
                colors = [image.getpixel((left + x, top + y))
                          for x, y in ((80, 20), (16, 18), (1, 20))]
                found += [f"{outer} > {inner}, copy {index % COPIES}, {part}: {color} != {expected}"
                          for part, color, expected in zip(("background", "text", "border"),
                                                           colors, wanted)
                          if expected and not near(color, expected)]
            return found
        # The first picture can be from before the page.
        for _ in range(20):
            if not (found := errors()):
                break
            time.sleep(.1)
        return found


def same_pixels(binary, control, url):
    """Compare the shaded page with another build, piece by piece."""
    def pictures(build):
        found = {}
        for shader in ("on", "off"):
            with shell(build, url, f"--vimbrowser-shader={shader}") as (browser, tab):
                height = browser.js(tab, "document.documentElement.style.scrollbarWidth='none';"
                                         "document.querySelectorAll('input').forEach(e => "
                                         "e.style.caretColor='transparent');"
                                         "document.documentElement.scrollHeight")
                for top in range(0, height, 600):
                    browser.js(tab, f"scrollTo(0, {top}); true")
                    time.sleep(.6)
                    found[f"shader {shader} at {top}"] = screenshot(browser, tab)
        return found

    with ThreadPoolExecutor(2) as pool:
        actual, expected = pool.map(pictures, (binary, control))
    assert actual.keys() == expected.keys(), (list(actual), list(expected))
    return [f"{name}: other pixels in {box}" for name in actual
            if (box := ImageChops.difference(actual[name], expected[name]).getbbox())]


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--reference", help="a stock Chromium that must give the same values")
    parser.add_argument("--control", help="an earlier build that must paint the same")
    args = parser.parse_args()
    with serve({"/": PAGE, "/painted": painted_page()}) as origin, ThreadPoolExecutor(3) as pool:
        url = origin + "/"
        runs = {
            "off": pool.submit(shell_values, args.binary, url, "--vimbrowser-shader=off"),
            "on": pool.submit(shell_values, args.binary, url, "--vimbrowser-shader=on"),
            "switched on": pool.submit(shell_values, args.binary, url, toggle=True),
            "on, without shared styles": pool.submit(
                shell_values, args.binary, url, "--vimbrowser-shader=on",
                "--disable-features=VimbrowserStyleSharing"),
        }
        reference = args.reference and pool.submit(chrome_values, args.reference, url)
        values = {name: run.result() for name, run in runs.items()}
        off = values.pop("off")
        # To know that the page does what it is meant to.
        seen = {value for value in off.values() if value}
        for value in ("rgb(26, 43, 60)", "rgb(255, 128, 0)", "rgb(255, 255, 255)", "9px"):
            assert value in seen, value
        errors = []
        if reference:
            stock = reference.result()
            errors += differences("off, stock", off, stock, stock)
            print(f"{len(stock)} values compared with stock Chromium", flush=True)
        for name, table in values.items():
            errors += differences(name, table, off, table | off)
        print(f"{len(off)} values compared with the shader off", flush=True)
        errors += painted(args.binary, origin + "/painted")
        if args.control:
            errors += same_pixels(args.binary, args.control, url)
        assert not errors, f"{len(errors)} errors:\n" + "\n".join(errors[:60])
    print("The page reads its own colours and shows ours.")


if __name__ == "__main__":
    main()
