#!/usr/bin/env python3
"""Check that a page looks the same after resizing, scrolling and tab switches.

python3 tests/engine_paint_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

The page has a long list with icons, many small layers, nested scrollers, and 3D
and collapsed transforms. Each view must return to the same pixels. With --control
every view must also equal the other build's. Use --gpu to test with the GPU.
Requires Pillow and websocket-client, and python-xlib to resize the window on Linux.
"""
import argparse
import base64
import io
import json
from pathlib import Path
import sys
import tempfile
import time

from PIL import Image, ImageChops

from engine_harness import MAC, launch, until


class Picture:
    """Pixels that compare equal within `tolerance` levels per channel."""
    tolerance = 0

    def __init__(self, image):
        self.image = image

    def __eq__(self, other):
        return self.image.size == other.image.size and all(
            high <= self.tolerance for _, high in
            ImageChops.difference(self.image, other.image).getextrema())


PAGE = r"""<!doctype html><title>Paint</title><style>
::-webkit-scrollbar { width: 9px; background: #eee }
::-webkit-scrollbar-thumb { background: #999 }
body { margin: 0; font: 14px sans-serif; background: #fff }
.row { display: flex; gap: 8px; height: 23px; border-bottom: 1px solid #ccc; overflow: hidden }
.layers, .cards { display: flex; flex-wrap: wrap; gap: 6px; padding: 8px }
.layer { width: 60px; height: 24px; will-change: transform; border-radius: 4px; border: 1px solid }
.cards { perspective: 500px; perspective-origin: 30% 40% }
.card { width: 110px; height: 60px; transform-style: preserve-3d; background: #dde }
.card b { display: block; transform: translateZ(18px) scale(.9); background: #fc8 }
.card i { display: block; transform: translate(6px, 4px) rotate(4deg); overflow: hidden; width: 70px }
.back { backface-visibility: hidden; background: #8cf }
.flat { transform: scaleX(0) }
.box { height: 150px; width: 45%; overflow: auto; border: 2px solid #484; float: left }
.box div { height: 40px; opacity: .7; clip-path: inset(3px round 9px) }
</style><section class=cards></section><section class=layers></section>
<section class=box></section><section class=box></section>
<section class=rows style="clear: both"></section><script>
const fill = (selector, count, html) => {
  for (const e of document.querySelectorAll(selector))
    e.innerHTML = Array.from({length: count}, (_, i) => html(i)).join('');
};
const color = i => `hsl(${i * 47 % 360} 70% 65%)`;
fill('.cards', 48, i => `<div class="card ${i % 6 == 5 ? 'back' : ''}"
  style="transform: rotateY(${i * 15}deg) rotateX(${i * 4}deg)">
  <b>card ${i}</b><i>inner ${i}</i><i class=${i % 4 ? '' : 'flat'}><u>deep</u></i></div>`);
fill('.layers', 160, i => `<div class=layer style="background: ${color(i)}">${i}</div>`);
fill('.box', 60, i => `<div style="background: ${color(i)}">nested ${i}</div>`);
fill('.rows', 1500, i => `<div class=row><svg width=20 height=20 viewBox="0 0 48 48">
  <g transform="rotate(${i} 24 24)"><path d="M6 6h36v36z" fill="${color(i)}"/></g></svg>
  <span>row ${i}</span><span style="background: ${color(i + 3)}">some words ${i * 7}</span></div>`);
</script>"""


def resize_window(browser, width, height):
    from Xlib import X, display
    x = display.Display(browser.display)
    try:
        windows = [w for w in x.screen().root.query_tree().children
                   if w.get_attributes().map_state == X.IsViewable and w.get_wm_protocols()]
        assert len(windows) == 1, windows
        windows[0].configure(width=width, height=height)
        x.sync()
    finally:
        x.close()


def viewport(browser, tab):
    return json.loads(browser.js(
        tab, "JSON.stringify([innerWidth, innerHeight, devicePixelRatio])"))


def settle(browser, tab):
    """Wait for a picture of the visible page at its final size.

    Until a new surface has its first frame, or if another resize replaces it, a
    screenshot can fail. Only this preparation may repeat one. It checks no pixels.
    Every capture that is compared must work the first time.
    """
    def steady():
        size = viewport(browser, tab)
        browser.js(tab, "window.framed = false; requestAnimationFrame(() =>"
                        " requestAnimationFrame(() => { framed = true; })); 0")
        until(lambda: browser.js(tab, "framed && !document.hidden"), "two frames", 30)
        return viewport(browser, tab) == size

    until(steady, "a steady size", 30)
    document = browser.js(tab, "performance.timeOrigin")

    def drawn():
        try:
            return browser.json("screenshot", tab)
        except RuntimeError as error:
            if str(error) != "screenshot: ERR screenshot failed or document changed":
                raise
            assert browser.js(tab, "performance.timeOrigin") == document, "page changed"
            print("no picture yet, trying again", file=sys.stderr)
            return None

    until(drawn, "a first picture", 60)


def resized(browser, tab, change, axis):
    before = viewport(browser, tab)[axis]
    change()
    until(lambda: viewport(browser, tab)[axis] != before, "the new size", 30)
    settle(browser, tab)


def capture(browser, tab):
    """The pixels once two captures in a row agree."""
    previous = []

    def settled():
        data = base64.b64decode(browser.json("screenshot", tab)["data"], validate=True)
        image = Image.open(io.BytesIO(data)).convert("RGB")
        previous.append(Picture(image))
        if len(previous) > 1 and previous[-1] == previous[-2]:
            return image
        time.sleep(0.05)
        return None

    image = until(settled, "a steady picture")
    # Ask only now. JavaScript would wake a hidden page before its capture does.
    width, height, scale = viewport(browser, tab)
    assert (abs(image.width - width * scale) <= 1 and
            abs(image.height - height * scale) <= 1), (image.size, width, height, scale)
    colors = image.getcolors(1 << 24)
    assert len(colors) > 100, f"{len(colors)} colors, the page is not painted"
    return previous[-1]


def views(browser, tab):
    """The page at each width and scroll offset."""
    # The sidebar only changes the width. Wait for the height of a new window.
    layouts = [("sidebar", 0, lambda: browser.ipc("sidebar-visibility", "on")),
               ("wide", 0, lambda: browser.ipc("sidebar-visibility", "off"))]
    if not MAC:
        layouts += [("small", 1, lambda: resize_window(browser, 760, 560)),
                    ("large", 1, lambda: resize_window(browser, 1280, 800))]
    result = {}
    for name, axis, change in layouts:
        resized(browser, tab, change, axis)
        for y in (0, 350, 9001, 1 << 30, 40):
            browser.js(tab, f"scrollTo(0, {y});"
                       f"document.querySelector('.box').scrollTop = {y % 1000}; 0")
            result[f"{name} at {y}"] = capture(browser, tab)
    return result


def run(binary, gpu):
    with tempfile.TemporaryDirectory(prefix="vb-paint-") as directory:
        page = Path(directory) / "paint.html"
        page.write_text(PAGE)
        with launch(binary, url=page.as_uri(), gpu=gpu) as browser:
            return check(browser)


def check(browser):
    tab = browser.json("tabs")["active_tabid"]
    browser.ipc("open-tab", "about:blank")
    other = until(lambda: next((t["id"] for t in browser.json("tabs")["tabs"]
                                if t["id"] != tab), None), "another tab")
    until(lambda: browser.js(tab, "document.readyState === 'complete' &&"
                                  " document.querySelectorAll('.row').length === 1500"),
          "the page", 30)
    if MAC:
        # A never-shown window also hides the selected tab on macOS.
        browser.ipc("tab-activity", tab, 300000)
    # Start from the size and sidebar that views() ends with. Every step waits for
    # a change, so that none is still under way when the next one starts.
    if browser.json("sidebar")["visible"]:
        resized(browser, tab, lambda: browser.ipc("sidebar-visibility", "off"), 0)
    if not MAC:
        resized(browser, tab, lambda: resize_window(browser, 760, 560), 1)
        resized(browser, tab, lambda: resize_window(browser, 1280, 800), 1)
    settle(browser, tab)
    first = views(browser, tab)
    assert (len({p.image.tobytes() for p in first.values()}) > len(first) // 2
            ), "the views do not differ"

    visible = capture(browser, tab)
    for _ in range(3):
        browser.ipc("tab-focus", other)
        # Give up the lease as well, so that the page really gets hidden.
        browser.ipc("tab-activity", tab, 0)
        until(lambda: browser.json("tabs")["visible_tabid"] == other, "the other tab")
        time.sleep(0.5)
        # The capture draws the hidden page again.
        assert capture(browser, tab) == visible, "changed while hidden"
        browser.ipc("tab-activity", tab, 0)
        time.sleep(0.5)
        browser.ipc("tab-focus", tab)
        until(lambda: browser.json("tabs")["visible_tabid"] == tab, "the page's tab")
        if not MAC:
            settle(browser, tab)
        assert capture(browser, tab) == visible, "changed after a tab switch"
    if MAC:
        browser.ipc("tab-activity", tab, 300000)

    # The same views again reuse or replace everything kept from the first time.
    for view, pixels in views(browser, tab).items():
        assert pixels == first[view], f"{view}: changed the second time"
    return first


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control", help="an earlier build that must look the same")
    parser.add_argument("--gpu", action="store_true")
    args = parser.parse_args()
    if MAC and args.gpu:
        # Apple GPUs may round a blended edge pixel one level up or down.
        Picture.tolerance = 1
    result = run(args.binary, args.gpu)
    if args.control:
        control = run(args.control, args.gpu)
        different = [view for view in result if not result[view] == control.get(view)]
        assert not different, f"differs from the control: {different}"
    print(json.dumps({"views": len(result), "compared": bool(args.control)}))


if __name__ == "__main__":
    main()
