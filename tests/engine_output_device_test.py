#!/usr/bin/env python3
"""Check that every way of putting a frame on the X screen shows the page.

Linux: python3 tests/engine_output_device_test.py build-ci/Release/vimbrowser

Each mode is a fresh browser with a disposable profile, on a private Xvfb:
  software  no GPU process, the software compositor draws into the window
  headless  --ozone-platform=headless, which has no X window to look at
  gl        the compositor on the machine's own GL driver. Only with --mode
  angle-vulkan  the same through ANGLE's Vulkan backend. Only with --mode, and
            the X server must have DRI3, or ANGLE cannot draw into a window
Every round paints a new color over the whole page and then a small box, and
looks for both in the pixels of the X server, so a stale frame, a missing
partial update and a window nobody draws all fail. The modes with a GPU then
crash its process until the browser gives up on it, with a round after each
crash. The last round must run on the software compositor. Each GPU process
must have the Vulkan libraries loaded if it draws with them, as the sandbox
does not let it load them later, and must not have them if it draws with GL.
Requires Xvfb, python3-pil with XCB support, and python3-websocket.
"""
import argparse
import base64
import io
import json
from pathlib import Path

from PIL import Image, ImageGrab

from engine_harness import launch, until

GPU = ("--ignore-gpu-blocklist",)
MODES = {
    "software": (),
    "headless": ("--ozone-platform=headless",),
    "gl": GPU,
    "angle-vulkan": (*GPU, "--use-gl=angle", "--use-angle=vulkan"),
}
CRASH_MODES = ("gl", "angle-vulkan")
# The browser changes to the next mode on the third crash, and there may be
# more than one mode between the first one and software.
MAX_CRASHES = 12
PAGE = ("data:text/html,<title>Output</title><style>body{margin:0;overflow:hidden}"
        "div{position:fixed;left:40px;top:40px;width:80px;height:80px}</style><div></div>")


def compositing(browser):
    return browser.browser_cdp("SystemInfo.getInfo")["gpu"]["featureStatus"]["gpu_compositing"]


def renderer(browser):
    return browser.browser_cdp("SystemInfo.getInfo")["gpu"]["auxAttributes"].get("glRenderer", "")


def gpu_process(browser):
    info = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    return next((p["id"] for p in info if p["type"].lower() == "gpu"), None)


def check_vulkan(browser):
    """Compare the GPU process's libraries with the renderer it reports."""
    pid, name = gpu_process(browser), renderer(browser)
    loaded = "libvulkan" in Path(f"/proc/{pid}/maps").read_text()
    if "Vulkan" in name:  # SwiftShader too: "ANGLE (Google, Vulkan 1.3.0 (SwiftShader ..."
        assert loaded, f"no Vulkan libraries for {name}"
    elif "OpenGL" in name and "zink" not in name.lower():
        assert not loaded, f"Vulkan libraries loaded for {name}"
    return name


def pixels(browser, tab, headless):
    if headless:
        data = base64.b64decode(browser.json("screenshot", tab)["data"], validate=True)
        return Image.open(io.BytesIO(data)).convert("RGB")
    return ImageGrab.grab(xdisplay=browser.display).convert("RGB")


def count(image, color):
    near = image.point([255 if abs(value - wanted) <= 3 else 0
                        for wanted in color for value in range(256)])
    # getcolors() has one entry for the pixels that are near in all channels.
    return sum(n for n, rgb in near.getcolors(8) if rgb == (255, 255, 255))


def check_round(browser, tab, number, headless):
    page, box = (20 + number * 11, 200, 90), (200, 20 + number * 11, 220)

    def shows(wanted_page, wanted_box):
        image = pixels(browser, tab, headless)
        area = image.width * image.height
        return (count(image, wanted_page) > area * 0.3 and
                (wanted_box is None or 6000 < count(image, wanted_box) < 7000))

    style = "document.body.style.background = 'rgb({},{},{})'; true"
    browser.js(tab, style.format(*page))
    until(lambda: shows(page, None), f"round {number}: the page color on screen", 20)
    browser.js(tab, style.replace("body", "querySelector('div')").format(*box))
    until(lambda: shows(page, box), f"round {number}: the box on screen", 20)


def run_mode(binary, mode, extra):
    headless = mode == "headless"
    with launch(binary, url=PAGE, gpu=mode in CRASH_MODES,
                switches=(*MODES[mode], *extra)) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title === 'Output' && !!document.body"),
              "the test page")
        check_round(browser, tab, 0, headless)
        seen, renderers = [compositing(browser)], []
        if mode in CRASH_MODES:
            assert "software" not in seen[0], f"{mode} started as {seen[0]}, so it proves nothing"
            if mode == "angle-vulkan":
                assert "Vulkan" in renderer(browser), renderer(browser)
            renderers.append(check_vulkan(browser))
            while "software" not in seen[-1]:
                assert len(seen) <= MAX_CRASHES, f"never fell back to software: {seen}"
                old = gpu_process(browser)
                browser.browser_cdp("Browser.crashGpuProcess")
                until(lambda: gpu_process(browser) not in (None, old), "a new GPU process", 20)
                check_round(browser, tab, len(seen), headless)
                seen.append(compositing(browser))
                renderers.append(check_vulkan(browser))
        return {"mode": mode, "compositing": seen, "renderers": renderers}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--mode", action="append", choices=MODES,
                        help="repeatable, default software and headless")
    parser.add_argument("--switch", action="append", default=[], metavar="SWITCH",
                        help="extra browser switch, repeatable")
    args = parser.parse_args()
    for mode in args.mode or ("software", "headless"):
        print(json.dumps(run_mode(args.binary, mode, args.switch)), flush=True)


if __name__ == "__main__":
    main()
