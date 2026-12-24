#!/usr/bin/env python3
"""Check WebGL 1 and 2, canvas and video by reading their pixels back.

Linux: python3 tests/engine_gl_test.py build-ci/Release/vimbrowser

Each mode is a fresh browser with a disposable profile, on a private display:
  software  WebGL through the bundled SwiftShader, video decoded on the CPU
  none      no GL at all: WebGL must be refused, 2D canvas and video must work
  hardware  the machine's own driver. Only runs when asked for with --mode
All checks run, the GPU process is crashed once, and all of them run again.

Pass browser switches with --switch, e.g. --switch=--enable-features=Vulkan. Run
an older build with the same arguments as a control for a failure.
Requires Xvfb on Linux, python3-pil and python3-websocket.
"""
import argparse
import base64
from contextlib import contextmanager
import http.server
import io
import json
from pathlib import Path
import threading
import time

from PIL import Image, ImageCms

from engine_harness import MAC, launch, until

SOFTWARE_VIDEO = "--disable-accelerated-video-decode"
MODES = {
    "software": ("--use-gl=angle", "--use-angle=swiftshader", SOFTWARE_VIDEO),
    "none": ("--disable-software-rasterizer", SOFTWARE_VIDEO),
    "hardware": (),
}
SOFTWARE_RENDERERS = ("swiftshader", "llvmpipe", "softpipe", "software")

RED, LIME, BLUE, WHITE = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)
BACKDROP = (68, 85, 102)
IMAGE, SWAPPED = [RED, LIME, BLUE, WHITE], [BLUE, WHITE, RED, LIME]
# The clips carry no color space, which means BT.601. The Mac GPU path converts
# its primaries to sRGB on screen.
MAC_VIDEO = {RED: (248, 36, 0), LIME: (63, 251, 0), BLUE: (26, 35, 255), WHITE: WHITE}
# Reading order on a two by two grid. Without GL the first two stay unpainted.
PANELS = ("webgl", "webgl2", "two", "video")

PAGE = """<!doctype html><title>GL</title>
<style>
html, body { margin: 0; height: 100%; overflow: hidden; background: #456; }
canvas, video { position: fixed; width: 50%; height: 50%; object-fit: fill; }
#webgl2, video { left: 50%; } #two, video { top: 50%; }
#webgl, #webgl2 { top: 0; } #webgl, #two { left: 0; }
</style>
<canvas id="webgl" width="64" height="64"></canvas>
<canvas id="webgl2" width="64" height="64"></canvas>
<canvas id="two" width="64" height="64"></canvas>
<video muted playsinline></video>
<script src="/test.js"></script>""".encode()


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        script = self.path == "/test.js"
        body = Path(__file__).with_suffix(".js").read_bytes() if script else PAGE
        self.send_response(200)
        self.send_header("Content-Type", "text/javascript" if script else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


@contextmanager
def serve():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/"
        finally:
            server.shutdown()
            thread.join()


def screenshot(browser, tab):
    response = browser.json("screenshot", tab)
    image = Image.open(io.BytesIO(base64.b64decode(response["data"], validate=True)))
    # macOS captures use the display's color space and embed its profile.
    profile = image.info.get("icc_profile")
    image = image.convert("RGB")
    if profile:
        image = ImageCms.profileToProfile(image, io.BytesIO(profile),
                                          ImageCms.createProfile("sRGB"))
    return image


def check_screen(browser, tab, webgl, colors, hardware):
    """The compositor must show what the page painted, one color per corner."""
    wanted = {(p, i): color for p in range(4) for i, color in enumerate(
        colors if webgl or p > 1 else [BACKDROP] * 4)}
    if MAC and hardware:
        wanted.update({(3, i): MAC_VIDEO[color] for i, color in enumerate(colors)})
    wrong = {}

    def matches():
        wrong.clear()
        image = screenshot(browser, tab)
        for (panel, corner), color in wanted.items():
            x = (panel % 2 * 4 + corner % 2 * 2 + 1) * image.width // 8
            y = (panel // 2 * 4 + corner // 2 * 2 + 1) * image.height // 8
            got = image.getpixel((x, y))
            if any(abs(a - b) > 16 for a, b in zip(got, color)):
                wrong[f"{PANELS[panel]} corner {corner}"] = f"{got}, wanted {color}"
        return not wrong

    try:
        until(matches, "the page on screen", 10)
    except AssertionError:
        return [f"screen: {name}: {value}" for name, value in wrong.items()]
    return []


def gpu_process(browser):
    info = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    found = [p["id"] for p in info if p["type"].lower() == "gpu"]
    return found[0] if len(found) == 1 else None


def run_checks(browser, tab, webgl, restarted, hardware):
    flags = f"{json.dumps(webgl)}, {json.dumps(restarted)}"
    browser.js(tab, f"start({flags}); true")
    until(lambda: browser.js(tab, "report !== null"), "the page's checks", 120)
    report = json.loads(browser.js(tab, "JSON.stringify(report)"))
    # Painted again, as the video checks may outlast an unpreserved frame.
    colors = "SWAPPED" if restarted else "IMAGE"
    browser.js(tab, f"""window.painted = null;
        display({json.dumps(webgl)}, {colors}).then(() => {{ painted = ""; }},
                                                    e => {{ painted = e.message; }}); true""")
    until(lambda: browser.js(tab, "painted !== null"), "the page to paint", 60)
    if error := browser.js(tab, "painted"):
        report["failures"].append(f"painting: {error}")
    report["failures"] += check_screen(browser, tab, webgl, SWAPPED if restarted else IMAGE,
                                       hardware)
    return report


def run_mode(binary, mode, extra, restart):
    began = time.monotonic()
    webgl = mode != "none"
    result = {"mode": mode, "checks": 0, "failures": []}
    with serve() as url, launch(binary, url=url, gpu=mode == "hardware",
                                switches=(*MODES[mode], *extra)) as browser:
        tab = browser.json("tabs")["active_tabid"]
        if MAC:
            # A never-shown window also hides the selected tab on macOS.
            browser.ipc("tab-activity", tab, 300000)
        until(lambda: browser.js(tab, "typeof start === 'function' && "
                                      "document.readyState === 'complete'"), "the test page")
        gpu = until(lambda: gpu_process(browser), "one GPU process") if restart else None

        for restarted in ([False, True] if restart else [False]):
            if restarted:
                browser.js(tab, f"watchRestart({json.dumps(webgl)}); true")
                browser.browser_cdp("Browser.crashGpuProcess")
                old = gpu
                until(lambda: gpu_process(browser) not in (None, old), "a new GPU process", 20)
                gpu = gpu_process(browser)
            report = run_checks(browser, tab, webgl, restarted,
                                mode == "hardware")
            label = "after GPU restart: " if restarted else ""
            result["checks"] += report["checks"]
            result["failures"] += [label + failure for failure in report["failures"]]
            # Recovering from a crash nobody asked for would otherwise pass.
            if restart and gpu_process(browser) != gpu:
                result["failures"].append(label + "the GPU process died during the checks")
                break
            if webgl:
                renderer = result["renderer"] = report["renderer"]
                software = any(n in (renderer or "").lower() for n in SOFTWARE_RENDERERS)
                if not renderer or software != (mode == "software"):
                    result["failures"].append(
                        f"{label}{mode} mode ran on {renderer!r}, so it proves nothing")
    result["seconds"] = round(time.monotonic() - began, 1)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--mode", action="append", choices=MODES,
                        help="repeatable, default software and none")
    parser.add_argument("--switch", action="append", default=[], metavar="SWITCH",
                        help="extra browser switch, repeatable")
    parser.add_argument("--no-restart", action="store_true",
                        help="skip the GPU process crash and the second round")
    args = parser.parse_args()
    # An in-process GPU thread would take the browser down with it.
    restart = not args.no_restart and "--in-process-gpu" not in args.switch
    failed = False
    for mode in args.mode or ("software", "none"):
        result = run_mode(args.binary, mode, args.switch, restart)
        failed |= bool(result["failures"])
        print(json.dumps(result, indent=2), flush=True)
    raise SystemExit(failed)


if __name__ == "__main__":
    main()
