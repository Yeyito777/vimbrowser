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
import hashlib
import io
import json
from pathlib import Path
import tempfile
import time

from PIL import Image

from engine_harness import MAC, launch, until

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


def capture(browser, tab):
    """The pixels once two captures in a row agree."""
    previous = []

    def settled():
        data = base64.b64decode(browser.json("screenshot", tab)["data"], validate=True)
        image = Image.open(io.BytesIO(data)).convert("RGB")
        previous.append((image.size, hashlib.sha256(image.tobytes()).hexdigest()))
        if len(previous) > 1 and previous[-1] == previous[-2]:
            return image
        time.sleep(0.05)
        return None

    image = until(settled, "a steady picture")
    colors = image.getcolors(1 << 24)
    assert len(colors) > 100, f"{len(colors)} colors, the page is not painted"
    return previous[-1]


def views(browser, tab):
    """The page at each width and scroll offset."""
    def viewport():
        return browser.js(tab, "innerWidth + 'x' + innerHeight")

    layouts = [("sidebar", lambda: browser.ipc("sidebar-visibility", "on")),
               ("wide", lambda: browser.ipc("sidebar-visibility", "off"))]
    if not MAC:
        layouts += [("small", lambda: resize_window(browser, 760, 560)),
                    ("large", lambda: resize_window(browser, 1280, 800))]
    result = {}
    for name, change in layouts:
        before = viewport()
        change()
        until(lambda: viewport() != before, "the new size")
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
    until(lambda: browser.js(tab, "document.querySelectorAll('.row').length") == 1500,
          "the page")
    if MAC:
        # A never-shown window also hides the selected tab on macOS.
        browser.ipc("tab-activity", tab, 300000)
    # Start from the size and sidebar that views() ends with.
    browser.ipc("sidebar-visibility", "off")
    if not MAC:
        resize_window(browser, 1280, 800)
    capture(browser, tab)
    first = views(browser, tab)
    assert len(set(first.values())) > len(first) // 2, "the views do not differ"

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
    result = run(args.binary, args.gpu)
    if args.control:
        control = run(args.control, args.gpu)
        different = [view for view in result if result[view] != control.get(view)]
        assert not different, f"differs from the control: {different}"
    print(json.dumps({"views": len(result), "compared": bool(args.control)}))


if __name__ == "__main__":
    main()
