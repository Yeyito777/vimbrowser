#!/usr/bin/env python3
"""Check colours that depend on the page's scheme, and automatic dark mode.

python3 tests/engine_color_scheme_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

Every SVG image has its own page inside, which takes its colours from the page
showing it. Each one must match a box styled with the same system colour, after
every change of scheme. Automatic dark mode must invert a line drawing and leave
a photo alone. The switch that hands images to the raster threads instead has
never changed them here, so with it only the page itself must turn dark.

With --control the same pixels must also come from another build.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import io
import json
import urllib.parse
import urllib.request

from PIL import Image, ImageChops

from engine_harness import launch, until

SYSTEM = ["Canvas", "CanvasText", "ButtonFace", "Field", "LinkText", "Highlight"]
GPU = ("--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader",
       "--ignore-gpu-blocklist", "--enable-gpu-rasterization")
RASTER = (*GPU, "--enable-raster-side-dark-mode-for-images")
CELL = 24


def cdp(sock, method, **params):
    sock.send(json.dumps({"id": 1, "method": method, "params": params}))
    while True:
        reply = json.loads(sock.recv())
        if reply.get("id") == 1:
            if "error" in reply:
                raise RuntimeError((method, reply["error"]))
            return reply["result"]


def svg(body, style=""):
    text = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{CELL}" height="{CELL}">'
            f'<style>{style}</style>{body}</svg>')
    return "data:image/svg+xml," + urllib.parse.quote(text)


def scheme_page():
    rows = []
    for scheme in ("light", "dark", "light dark"):
        for number, color in enumerate(SYSTEM):
            # A number in the text makes every image a different document.
            image = svg(f'<rect width="99" height="99" fill="{color}"/><desc>{number}</desc>',
                        ":root{color-scheme:light dark}")
            rows.append(f'<div style="color-scheme:{scheme}"><i style="background:{color}"></i>'
                        f'<img src="{image}"><i style="background-image:url(&quot;{image}&quot;)">'
                        f'</i></div>')
    image = svg('<rect width="99" height="99"/>',
                "rect{fill:#0a0}@media(prefers-color-scheme:dark){rect{fill:#a0a}}")
    rows.append(f'<div class="media"><i></i><img src="{image}"><i></i></div>')
    return ('<!doctype html><style>:root{color-scheme:light dark}body{margin:0;width:400px}'
            # Highlight is see-through, so what lies behind it must not change.
            f'div{{height:{CELL}px;display:flex;background:#fff;forced-color-adjust:none}}'
            f'i,img{{width:{CELL}px;height:{CELL}px;'
            'display:block}.media i{background:#0a0}'
            '@media(prefers-color-scheme:dark){.media i{background:#a0a}}</style>' + "".join(rows))


def dark_page():
    def png(draw):
        picture = Image.new("RGB", (100, 100), "white")
        draw(picture)
        data = io.BytesIO()
        picture.save(data, "PNG")
        return "data:image/png;base64," + base64.b64encode(data.getvalue()).decode()

    def lines(picture):
        for y in (20, 60):
            picture.paste((0, 0, 0), (20, y, 80, y + 20))

    def photo(picture):
        picture.putdata([(x * 7 % 256, y * 11 % 256, x * y % 256)
                         for y in range(100) for x in range(100)])

    # Only small images are looked at; large ones always count as photos.
    return ('<!doctype html><style>body{margin:0;background:#fff;color:#000}'
            'img{display:block;width:40px;height:40px}'
            f'</style><img src="{png(lines)}"><img src="{png(photo)}"><p>text</p>')


def run(binary, switches=()):
    """Screenshots of both pages in every mode."""
    shots = {}
    with launch(binary, url="about:blank", switches=switches, gpu=bool(switches)) as browser:
        tab = browser.json("tabs")["active_tabid"]
        with urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list", timeout=5) as r:
            page = next(t for t in json.load(r) if t["type"] == "page")
        import websocket
        sock = websocket.create_connection(page["webSocketDebuggerUrl"], timeout=20,
                                           suppress_origin=True)
        try:
            def show(source):
                cdp(sock, "Page.enable")
                frame = cdp(sock, "Page.getFrameTree")["frameTree"]["frame"]["id"]
                cdp(sock, "Page.setDocumentContent", frameId=frame, html=source)
                until(lambda: browser.js(tab, "[...document.images].every(i => i.complete)"),
                      "images loaded")

            def shoot():
                last = None
                for _ in range(20):
                    browser.js(tab, "new Promise(r => requestAnimationFrame(() => "
                                    "requestAnimationFrame(() => r(1))))")
                    data = cdp(sock, "Page.captureScreenshot", format="png")["data"]
                    if data == last:
                        break
                    last = data
                else:
                    raise RuntimeError("The page never stopped changing")
                return Image.open(io.BytesIO(base64.b64decode(data))).convert("RGB")

            def media(scheme, forced):
                cdp(sock, "Emulation.setEmulatedMedia", features=[
                    {"name": "prefers-color-scheme", "value": scheme},
                    {"name": "forced-colors", "value": forced}])

            show(scheme_page())
            # Light comes back at the end: a shared set of colours must follow.
            for step, mode in enumerate([("light", "none"), ("dark", "none"), ("dark", "active"),
                                         ("light", "active"), ("light", "none")]):
                media(*mode)
                shots[("scheme", step, *mode)] = shoot()
            show(dark_page())
            for enabled in (False, True, False):
                cdp(sock, "Emulation.setAutoDarkModeOverride", enabled=enabled)
                shots[("auto", len(shots), enabled)] = shoot()
        finally:
            sock.close()
    return shots


def check_scheme(name, image):
    colors = []
    for row in range(len(SYSTEM) * 3 + 1):
        cells = [image.getpixel((CELL * column + CELL // 2, CELL * row + CELL // 2))
                 for column in range(3)]
        # Forced colours apply to the page and not to the document in an image.
        boxes = cells[1:] if name[-1] == "active" and row < len(SYSTEM) * 3 else cells
        assert len(set(boxes)) == 1, (name, row, cells)
        colors.append(cells[0])
    return colors


def check(shots, raster_side):
    schemes = {k: check_scheme(k, v) for k, v in shots.items() if k[0] == "scheme"}
    light, dark, dark_forced, light_forced, again = schemes.values()
    assert light == again and light != dark, (light, again, dark)
    assert light[-1] == (0, 170, 0) and dark[-1] == (170, 0, 170), (light[-1], dark[-1])
    # Fixed schemes ignore the preference, "light dark" follows it.
    count = len(SYSTEM)
    assert light[:2 * count] == dark[:2 * count], (light, dark)
    assert light[2 * count:3 * count] == light[:count]
    assert dark[2 * count:3 * count] == light[count:2 * count]
    assert dark_forced != dark and light_forced != light
    off, on, off_again = [v for k, v in shots.items() if k[0] == "auto"]
    assert ImageChops.difference(off, off_again).getbbox() is None
    paper, line = (3, 3), (20, 12)
    assert off.getpixel(paper) == (255, 255, 255) and off.getpixel(line) == (0, 0, 0)
    assert max(on.getpixel((300, 300))) < 60, on.getpixel((300, 300))
    assert raster_side or max(on.getpixel(paper)) < 60 and min(on.getpixel(line)) > 180, (
        on.getpixel(paper), on.getpixel(line))
    photo = (0, 40, 40, 80)
    assert ImageChops.difference(off.crop(photo), on.crop(photo)).getbbox() is None


def same(first, second):
    assert first.keys() == second.keys()
    for name in first:
        box = ImageChops.difference(first[name], second[name]).getbbox()
        assert box is None, (name, box)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--control")
    args = parser.parse_args()
    binaries = [args.binary] + ([args.control] if args.control else [])
    modes = [(), GPU, RASTER]
    with ThreadPoolExecutor(len(modes)) as pool:
        results = list(pool.map(lambda job: run(*job), [(b, m) for b in binaries for m in modes]))
    for index, result in enumerate(results):
        mode = index % len(modes)
        check(result, modes[mode] == RASTER)
        # Software and GPU drawing may round differently: compare the same mode.
        same(results[mode], result)
    print(f"PASS colour schemes, SVG images and automatic dark mode, {len(results)} runs")


if __name__ == "__main__":
    main()
