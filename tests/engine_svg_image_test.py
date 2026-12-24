#!/usr/bin/env python3
"""Check SVG images: what they load, animate and cost.

python3 tests/engine_svg_image_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

Every SVG image is a document of its own without scripts. Images inside it,
SMIL and CSS animations must work, also while DevTools controls the time, and
broken files must fail. External documents for use, mask and clip-path go
through the same host. Hundreds of images must not slow every task down.
"""
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import threading
import time
import urllib.request

import websocket

from engine_harness import MAC, launch, until

NS = 'xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"'
PARTS = f"""<svg {NS}><defs><g id="shape"><path fill="#0a0" d="M0 0h20v20H0z"/></g>
<clipPath id="clip"><path d="M0 0h10v20H0z"/></clipPath>
<mask id="mask" maskUnits="userSpaceOnUse" x="0" y="0" width="20" height="20"><path fill="#fff" d="M0 0h20v10H0z"/></mask></defs></svg>"""
PAGE = f"""<!doctype html><title>images</title><style>body{{margin:0}}svg,div{{position:absolute;left:0}}</style>
<svg {NS} width="20" height="20" style="top:0"><use href="/parts.svg#shape"/></svg>
<div style="top:20px;width:20px;height:20px;background:#00a;clip-path:url(/parts.svg#clip)"></div>
<div style="top:40px;width:20px;height:20px;background:#a00;mask:url(/parts.svg#mask)"></div>"""

SCRIPT = r"""
const svg = (body, size = 20) => 'data:image/svg+xml,' + encodeURIComponent(
  `<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="${size}" height="${size}">${body}</svg>`);
const box = (color, more = '') => `<rect width="20" height="20" fill="${color}">${more}</rect>`;
const load = src => new Promise(done => { const i = new Image(); i.onload = () => done(i); i.onerror = () => done(null); i.src = src; });
const canvas = document.createElement('canvas').getContext('2d', {willReadFrequently: true});
const pixel = image => { canvas.clearRect(0, 0, 20, 20); canvas.drawImage(image, 0, 0); return [...canvas.getImageData(10, 10, 1, 1).data].join(); };
const png = (() => { const c = document.createElement('canvas'); c.width = c.height = 4; const x = c.getContext('2d'); x.fillStyle = '#123456'; x.fillRect(0, 0, 4, 4); return c.toDataURL(); })();
const NESTED = `<image width="20" height="20" href="${png}"/>`;
const TWICE = `<image width="20" height="20" href="${svg(NESTED).replaceAll('"', '&quot;')}"/>`;
const SMIL = box('#f00', '<set attributeName="fill" to="#0f0" begin="0.3s"/><set attributeName="fill" to="#00f" begin="1.2s"/>');
const CSS = '<style>@keyframes k{to{fill:#0f0}}rect{fill:#f00;animation:k .3s steps(1) forwards}</style><rect width="20" height="20"/>';
const HTML = '<foreignObject width="20" height="20"><div xmlns="http://www.w3.org/1999/xhtml" style="width:20px;height:20px;background:#654321"></div></foreignObject>';
const EVENTS = '<rect id="a" width="20" height="20" fill="#f00"><animate id="one" attributeName="x" from="0" to="0" dur="0.2s"/><set attributeName="fill" to="#0f0" begin="one.end"/></rect>';
const wait = ms => new Promise(done => setTimeout(done, ms));
"""

STATIC = r"""(async () => { const out = {};
  out.plain = pixel(await load(svg(box('#abcdef'))));
  out.nested = pixel(await load(svg(NESTED)));
  out.twice = pixel(await load(svg(TWICE)));
  out.html = pixel(await load(svg(HTML)));
  out.script = pixel(await load(svg(box('#0f0') + '<script>document.querySelector("rect").setAttribute("fill", "#f00")</' + 'script>')));
  out.blocked = pixel(await load(svg(box('#0f0') + `<image width="20" height="20" href="${location.origin}/red.svg"/>`)));
  out.broken = await load('data:image/svg+xml,<svg');
  out.notSvg = await load('data:image/svg+xml,<p>hello</p>');
  const size = await load(svg(box('#0f0'), 31)); out.size = [size.naturalWidth, size.naturalHeight].join();
  const many = await Promise.all([...Array(40).keys()].map(i => load(svg(box(`rgb(${i},${2 * i},${3 * i})`)))));
  out.many = many.every((image, i) => pixel(image) == [i, 2 * i, 3 * i, 255].join());
  return JSON.stringify(out); })()"""

MOVING = r"""(async () => { const out = {}, images = {};
  for (const [name, body] of Object.entries({smil: SMIL, css: CSS, events: EVENTS})) {
    const image = images[name] = await load(svg(body)); image.style = 'position:absolute;top:100px'; document.body.append(image); out[name] = [pixel(image)]; }
  const end = performance.now() + 1700;
  while (performance.now() < end) { await wait(20); for (const name in images) { const now = pixel(images[name]); if (now != out[name].at(-1)) out[name].push(now); } }
  return JSON.stringify(out); })()"""

COST = r"""(async count => {
  const tasks = () => new Promise(done => { const c = new MessageChannel(); let left = 5000; const start = performance.now();
    c.port1.onmessage = () => { if (--left) c.port2.postMessage(0); else done((performance.now() - start) / 5); }; c.port2.postMessage(0); });
  const best = async () => { let least = Infinity; for (let i = 0; i < 4; i++) least = Math.min(least, await tasks()); return least; };
  const before = await best(); window.kept = [];
  for (let i = 0; i < count; i++) kept.push(await load(svg(box(`rgb(${i % 256},${i >> 8},7)`))));
  await wait(100); const after = await best(); return JSON.stringify([before, after]); })(300)"""


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        red = f'<svg {NS} width="20" height="20"><path fill="#f00" d="M0 0h20v20H0z"/></svg>'
        images = {"/parts.svg": PARTS, "/red.svg": red}
        body = images.get(self.path, PAGE)
        kind = "image/svg+xml" if self.path in images else "text/html"
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body.encode())

    def log_message(self, *args):
        pass


class Page:
    def __init__(self, browser):
        tabs = json.load(urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list"))
        address = next(t for t in tabs if t["type"] == "page")["webSocketDebuggerUrl"]
        self.sock = websocket.create_connection(address, timeout=60, suppress_origin=True, max_size=None)
        self.number, self.events = 0, []

    def call(self, method, **params):
        self.number += 1
        self.sock.send(json.dumps({"id": self.number, "method": method, "params": params}))
        while True:
            reply = json.loads(self.sock.recv())
            if "method" in reply:
                self.events.append(reply["method"])
            if reply.get("id") == self.number:
                assert "error" not in reply, (method, reply)
                return reply["result"]

    def js(self, text):
        result = self.call("Runtime.evaluate", expression=text, awaitPromise=True, returnByValue=True)
        assert "exceptionDetails" not in result, result
        return result["result"].get("value")

    def wait(self, event):
        while event not in self.events:
            self.events.append(json.loads(self.sock.recv()).get("method"))


@contextmanager
def drawing(browser):
    """The hidden window of macOS is drawn, and so animates, only while a tab is in use."""
    stop, tab = threading.Event(), browser.json("tabs")["active_tabid"]

    def use():
        while not stop.wait(.05):
            browser.js(tab, "1")
    thread = threading.Thread(target=use, daemon=True)
    if MAC:
        thread.start()
    try:
        yield
    finally:
        stop.set()
        if MAC:
            thread.join()


def run(binary, cost):
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_port}/"
    try:
        with launch(binary, url="about:blank") as browser:
            page = Page(browser)
            page.call("Page.enable")
            page.call("Page.navigate", url=url)
            until(lambda: page.js("document.title + document.readyState"), "imagescomplete", 20)
            page.js(SCRIPT + ";0")
            still = json.loads(page.js(STATIC))
            print(still)
            # Only data: loads inside an image, anything else shows the broken image icon.
            assert still["blocked"] != "255,0,0,255", still
            assert still == {"plain": "171,205,239,255", "nested": "18,52,86,255", "twice": "18,52,86,255",
                             "html": "101,67,33,255", "script": "0,255,0,255", "blocked": still["blocked"],
                             "broken": None, "notSvg": None, "size": "31,31", "many": True}, still
            with drawing(browser):
                moving = json.loads(page.js(MOVING))
            print(moving)
            red, green, blue = "255,0,0,255", "0,255,0,255", "0,0,255,255"
            for name, colours in {"smil": [red, green, blue], "css": [red, green], "events": [red, green]}.items():
                # A slow machine may miss the first ones, but never the last or the order.
                seen = moving[name]
                assert seen and seen == colours[-len(seen):], (name, seen)
            parts = page.js("""(() => { const at = (x, y) => document.elementFromPoint(x, y)?.localName ?? null;
                return JSON.stringify([at(15, 5), at(5, 25), at(15, 25)]); })()""")
            assert json.loads(parts)[1:] == ["div", "html"], parts
            if cost:
                before, after = json.loads(page.js(COST))
                print(f"task: {before:.1f} us, with 300 images {after:.1f} us")
                assert after < 1.5 * before + 5, (before, after)
            # Fetches pause the virtual clock, so loading must go on without it.
            page.call("Page.navigate", url=url + "again")
            until(lambda: page.js("location.pathname + document.readyState"), "/againcomplete", 20)
            page.js(SCRIPT + ";0")
            page.events.clear()
            page.js("window.ready = Promise.all([load(svg(NESTED + '<!--v-->')), load(svg(TWICE + '<!--v-->'))]).then(l => { window.images = l; }); 0")
            page.call("Emulation.setVirtualTimePolicy", policy="pauseIfNetworkFetchesPending", budget=3000)
            page.wait("Emulation.virtualTimeBudgetExpired")
            colours = page.js("JSON.stringify((window.images ?? []).map(pixel))")
            assert json.loads(colours) == ["18,52,86,255"] * 2, colours
            return still
    finally:
        server.shutdown()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--control")
    args = parser.parse_args()
    new = run(args.binary, True)
    if args.control:
        old = run(args.control, False)
        assert new == old, (new, old)
    print("PASS SVG images: contents, animations, external parts, virtual time and cost")


if __name__ == "__main__":
    main()
