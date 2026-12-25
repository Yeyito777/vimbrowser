#!/usr/bin/env python3
"""Check that very long filter chains neither crash a tab nor the browser.

python3 tests/engine_filter_chain_test.py build-source/Release/vimbrowser

Skia evaluates a chain of filters recursively. A page with thousands of them
overflowed the stack of a raster thread or of the GPU process, and the browser
exits when that process keeps crashing. Blink now leaves out what makes a chain
longer than 500 (FilterEffect::kMaxChainLength). Chains up to there must work, and
a longer one must look like its first 500 effects. Requires Pillow.
"""
import argparse
import base64
import io
from pathlib import Path
import tempfile

from PIL import Image

from engine_harness import BrowserExited, launch, until

LIMIT = 500
PAGE = """<!doctype html><title>%(name)s</title><style>
body { margin: 0; background: #fff } #box { width: 20px; height: 20px; background: #00f }
svg { position: absolute; width: 0; height: 0 } canvas { display: block }</style>
<svg><filter id=chain filterUnits=userSpaceOnUse x=0 y=0 width=900 height=20
  color-interpolation-filters=sRGB>%(primitive)s</filter>
<filter id=shift filterUnits=userSpaceOnUse x=0 y=0 width=900 height=20
  color-interpolation-filters=sRGB><feOffset dx=1 /></filter></svg>%(body)s
<script>const N = %(count)d; chain.innerHTML = chain.innerHTML.repeat(N); %(script)s</script>"""
BOX = "<div id=box></div>"
SVG = "box.style.filter = 'url(#chain)';"
CANVAS = """const c = document.querySelector('canvas').getContext('2d');
c.filter = 'url(#chain)'; c.fillStyle = '#00f'; c.fillRect(0, 0, 20, 20);"""


def css(name, value):
    return f"box.style.{name} = Array(N).fill('{value}').join(' ');"


# Each effect of these moves the box by one pixel.
MOVES = {
    "svg offset": ("<feOffset dx=1 />", BOX, SVG),
    "css url": ("", BOX, css("filter", "url(#shift)")),
    "canvas": ("<feOffset dx=1 />", "<canvas width=900 height=20></canvas>", CANVAS),
    "canvas urls": ("", "<canvas width=900 height=20></canvas>",
                    CANVAS.replace("'url(#chain)'", "Array(N).fill('url(#shift)').join(' ')")),
}
# These use the most stack. The blurs are small because hundreds of large ones take
# seconds, and drop-shadow() is not here because each one doubles the time.
SURVIVE = {
    "svg morphology": ("<feMorphology operator=dilate radius=1 />", BOX, SVG),
    "svg lighting": ("<feDiffuseLighting><feDistantLight azimuth=1 /></feDiffuseLighting>", BOX, SVG),
    "svg merge": ("<feMerge><feMergeNode /></feMerge>", BOX, SVG),
    "svg displacement": ("<feDisplacementMap in2=SourceGraphic scale=3 />", BOX, SVG),
    "svg color spaces": ("<feColorMatrix type=saturate values=.9 />"
                         "<feColorMatrix type=saturate values=.9 color-interpolation-filters=linearRGB />", BOX, SVG),
    "css blur": ("", BOX, css("filter", "blur(.1px)")),
    "css backdrop": ("", BOX, css("backdropFilter", "blur(.1px)")),
    "css mixed": ("", BOX, css("filter", "url(#shift) blur(.1px) grayscale(.5)")),
}


def check_tab(browser, tab):
    crashed = next(t["crashed"] for t in browser.json("tabs")["tabs"] if t["id"] == tab)
    assert not crashed, "the tab crashed"


def picture(browser, tab):
    """The page as painted."""
    def drawn():
        check_tab(browser, tab)
        try:
            return browser.json("screenshot", tab)["data"]
        except RuntimeError as error:
            if str(error) != "screenshot: ERR screenshot failed or document changed":
                raise
            return None
    data = until(drawn, "a picture", 60)
    return Image.open(io.BytesIO(base64.b64decode(data))).convert("RGB")


def show(binary, directory, name, parts, count):
    primitive, body, script = parts
    page = directory / "page.html"
    page.write_text(PAGE % {"name": f"{name} {count}", "primitive": primitive, "body": body,
                            "script": script, "count": count})
    with launch(binary, url=page.as_uri()) as browser:
        tab = browser.json("tabs")["active_tabid"]

        def loaded():
            check_tab(browser, tab)
            try:
                return browser.js(tab, "document.title + document.readyState") == f"{name} {count}complete"
            except RuntimeError as error:
                if "js frame disconnected" not in str(error):
                    raise
                return False  # The page is just replacing the first empty one.
        until(loaded, f"{name} {count}", 60)
        image = picture(browser, tab)
        check_tab(browser, tab)
        return image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    args = parser.parse_args()
    failures = []
    with tempfile.TemporaryDirectory(prefix="vb-filter-") as tmp:
        for name, parts in {**MOVES, **SURVIVE}.items():
            for count in (50, LIMIT, 10000, 60000) if name in MOVES else (10000,):
                # Each has its own browser, which may not survive.
                try:
                    image = show(args.binary, Path(tmp), name, parts, count)
                    if name in MOVES:
                        blue = [x for x in range(image.width) if image.getpixel((x, 10)) == (0, 0, 255)]
                        left = min(count, LIMIT)
                        assert blue == list(range(left, left + 20)), (left, blue[:1], blue[-1:])
                    print(f"{name}, {count}: ok")
                except (AssertionError, BrowserExited, RuntimeError, OSError) as error:
                    failures.append((name, count))
                    print(f"{name}, {count}: FAILED {str(error).strip().splitlines()[-1][:200]}")
    assert not failures, failures
    print("PASS long filter chains")


if __name__ == "__main__":
    main()
