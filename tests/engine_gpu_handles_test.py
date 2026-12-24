#!/usr/bin/env python3
"""Check that the GPU process lets go of a tab's shared memory when it closes.

python3 tests/engine_gpu_handles_test.py build-ci/Release/vimbrowser

Every tab draws text, an image, a 2D canvas and WebGL. Each of them hands shared
memory to the GPU process. After many tabs were opened and closed the process
may not hold more descriptors or mappings than after the first few: glyphs that
stayed in Skia's cache once kept one page per closed tab. Linux only, as the
numbers come from /proc.
"""
import argparse
import collections
import os
import re
import urllib.parse

from engine_harness import MAC, launch, until

PAGE = """<!doctype html><title>loading</title><body style="font:20px serif">
<h1>Tab NUMBER</h1><p>Some <b>bold</b>, <i>slanted</i> and <code>fixed</code> text.
<img src="data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='90' height='90'><circle cx='45' cy='45' r='40'/></svg>">
<canvas id=flat width=90 height=90></canvas><canvas id=deep width=90 height=90></canvas>
<script>
  const pixels = flat.getContext('2d');
  pixels.fillText('canvas NUMBER', 5, 20);
  const gl = deep.getContext('webgl');
  if (gl) { gl.clearColor(0, 1, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT); }
  onload = () => { let left = 4; (function step() {
    pixels.fillRect(left * 9, 40, 5, 5);
    if (left--) requestAnimationFrame(step); else document.title = gl ? 'drawn webgl' : 'drawn';
  })(); };
</script>"""
SLACK = 10  # Mojo's own buffers and the threads that start late.


def held(pid):
    """What the process holds: descriptors by kind and shared mappings."""
    found = collections.Counter()
    for entry in os.scandir(f"/proc/{pid}/fd"):
        try:
            target, size = os.readlink(entry.path), os.stat(entry.path).st_size
        except FileNotFoundError:
            continue
        kind = re.sub(r":\[\d+\]", "", target)
        found[f"{kind} of {size} bytes" if "chromium-shm" in kind else kind] += 1
    with open(f"/proc/{pid}/maps") as maps:
        found["shared mappings"] = sum("chromium-shm" in line for line in maps)
    return found


def check(binary, tabs, switches, webgl):
    with launch(binary, url="about:blank", gpu=True, switches=switches) as browser:
        def gpu_process():
            found = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
            return next((p["id"] for p in found if p["type"].lower() == "gpu"), None)

        def cycle(count):
            for number in range(count):
                page = "data:text/html," + urllib.parse.quote(PAGE.replace("NUMBER", str(number)))
                tab = browser.json("open-tab", page)["tabs"][-1]["id"]
                title = until(lambda: next((title for title in [browser.js(tab, "document.title")]
                                            if title.startswith("drawn")), None), "the tab's frames")
                assert ("webgl" in title) == webgl, title
                browser.ipc("tab-close", tab)

        cycle(8)
        pid = until(gpu_process, "the GPU process")
        before = held(pid)
        cycle(tabs)

        def grown():
            return {kind: count - before[kind] for kind, count in held(pid).items()
                    if count - before[kind] > SLACK}
        try:
            until(lambda: not grown(), "closed tabs to be let go", 8)
        except AssertionError:
            raise AssertionError(f"{tabs} closed tabs left behind: {grown()}") from None
        assert gpu_process() == pid, "the GPU process was restarted"
        after = held(pid)
        print(f"{' '.join(switches)}: {tabs} tabs, {sum(before.values())} -> "
              f"{sum(after.values())} descriptors and mappings", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--tabs", type=int, default=100)
    args = parser.parse_args()
    if MAC:
        print("skipped: needs /proc")
        return
    check(args.binary, args.tabs, ["--use-angle=swiftshader", "--enable-gpu-rasterization"], True)
    check(args.binary, args.tabs, ["--disable-gpu"], False)


if __name__ == "__main__":
    main()
