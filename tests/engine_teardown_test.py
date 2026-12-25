#!/usr/bin/env python3
"""Check that documents are torn down quickly, completely and without a crash.

python3 tests/engine_teardown_test.py build-source/Release/vimbrowser

While a document shuts down its boxes are only unlinked. Nothing is marked for
layout or paint, as it won't be drawn again. Frames with every kind of box are
removed or navigated here while they scroll, animate, select text, have the
focus or a fullscreen element. Nothing of the old document may stay on screen,
what is around it must move up, and the next document must work. Removing a
frame with a long list must cost much less than laying it out.
"""
import argparse
import base64
import functools
import http.server
import io
import json
import tempfile
import threading
import urllib.request
from contextlib import contextmanager
from pathlib import Path

from PIL import Image
import websocket

from engine_harness import launch, until

COST_LIMIT = 0.085  # 0.05 now, 0.12 when every box was removed from a tree that is kept up to date.
PARTS = r"""[
 '<ol reversed><li>a<li value=7>b<ul><li>c</ul><li style="contain:style">d</ol><menu><li style="display:inline list-item">e</menu>',
 '<q>a <q>b</q></q><style>i::before{counter-increment:n;content:counter(n) open-quote}i::after{content:close-quote}</style><i>x</i><i>y</i>',
 '<table border=1><colgroup><col style="background:red"><col></colgroup><caption>c</caption><thead><tr><th>h<tbody><tr><td rowspan=2>a<td>b<tr><td>c</table><div style="display:table-cell">x</div>',
 '<svg width=90 height=40><defs><linearGradient id=g><stop stop-color=red /></linearGradient><clipPath id=c><rect width=50 height=30 /></clipPath><filter id=f><feGaussianBlur stdDeviation=2 /></filter><mask id=m><rect width=9 height=9 fill=white /></mask><pattern id=p width=5 height=5><path d="M0 0h2"/></pattern><marker id=k><path d="M0 0h2"/></marker></defs><g clip-path="url(#c)" filter="url(#f)"><rect width=80 height=30 fill="url(#g)" mask="url(#m)"/><path d="M0 0L30 9" stroke="url(#p)" marker-end="url(#k)"/></g><text y=20>t<tspan>u</tspan><textPath href="#x">v</textPath></text><use href="#g"/><foreignObject width=20 height=20><p>f</foreignObject></svg>',
 '<div style="clip-path:url(#c);filter:url(#f)">clipped</div><div style="mask:linear-gradient(red,transparent);backdrop-filter:blur(2px)">m</div>',
 '<div style="overflow:auto;height:60px" class=scroll><div style="position:sticky;top:0">s</div><p>one<p>two<p>three<p>four<p>five<p>six</div>',
 '<div style="position:relative;visibility:hidden"><b style="visibility:visible;position:absolute;z-index:2">v</b><b style="position:fixed;top:0">f</b></div>',
 '<div style="columns:3"><p>some text in columns<h3 style="column-span:all">span</h3><p>more text<span style="position:absolute">o</span></div>',
 '<div style="display:grid;grid:auto/1fr 1fr"><p>a<p>b<div style="display:grid;grid-column:1/3;grid-template-columns:subgrid"><i>c</i></div></div><div style="display:flex">a<b>b</b></div>',
 '<fieldset><legend>l</legend><input value=v><input type=range><input type=date><input type=checkbox><input type=file><textarea>t</textarea><select><option>o</select><select size=2><option>p</select><button>b</button><progress value=.5></progress><meter value=.5></meter></fieldset>',
 '<details open><summary>s</summary>d</details><ruby>r<rt>t</ruby><p style="float:left;shape-outside:circle(9px);width:20px">f<p>x<br>y<wbr>z&shy;w<p dir=rtl>&#1488;b',
 '<style>p::first-letter{float:left;font-size:2em}p::first-line{color:red}</style><p>first letter and line<p>again',
 '<style>@keyframes a{to{transform:rotate(1turn);opacity:.2}}</style><div style="animation:a 1s infinite;width:20px">an</div><div style="will-change:transform;transition:all 1s">w</div>',
 '<style>.n{anchor-name:--a}.t{position:absolute;position-anchor:--a;top:anchor(bottom)}</style><span class=n>n</span><span class=t>t</span>',
 '<video controls width=90 height=40></video><canvas width=9 height=9></canvas><img width=9 height=9 src="data:image/svg+xml,<svg xmlns=\'http://www.w3.org/2000/svg\'/>"><object data="data:text/html,o"></object><iframe srcdoc="<ol><li>inner"></iframe>',
 '<div class=shadow></div><div popover class=pop>pop</div><dialog class=dlg>dialog</dialog><div style="content-visibility:auto">cv</div><div style="content-visibility:hidden">h</div><div style="display:contents"><p>c</div>',
 '<math><mfrac><mi>a</mi><msqrt><mn>2</mn></msqrt></mfrac></math><marquee>m</marquee><div contenteditable class=edit>edit <b>me</b></div><span style="-webkit-box-reflect:below">r</span>']"""
SCRIPT = r"""(async () => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
const parts = PARTS, main = document.querySelector('main'), seen = new Set(); const frame = () => new Promise(done => { requestAnimationFrame(done); setTimeout(done, 100); });
for (let i = 0; i < 40; i++) {
  const f = document.createElement('iframe'); f.style = 'width:300px;height:150px'; main.append(f); const d = f.contentDocument;
  d.body.innerHTML = [...Array(3 + next(9))].map(() => { const k = next(parts.length); seen.add(k); return parts[k]; }).join('');
  const all = s => [...d.querySelectorAll(s)];
  for (const e of all('.shadow')) e.attachShadow({mode: 'open'}).innerHTML = '<ol><li><slot></slot><li>s</ol>';
  d.body.offsetHeight;
  if (next(2)) for (const e of all('.dlg')) e.showModal(); if (next(2)) for (const e of all('.pop')) e.showPopover();
  if (next(2)) for (const e of all('.scroll')) { e.scrollTop = 40; f.contentWindow.scrollTo(0, 50); }
  if (next(2)) d.getSelection().selectAllChildren(d.body); else if (next(2)) { const e = all('input, .edit, textarea'); if (e.length) e[next(e.length)].focus(); }
  if (next(2)) await frame();
  if (next(3) == 0) for (const e of all('.scroll')) { e.children[1].before('new'); d.body.offsetHeight; }
  if (next(3) == 0) { all('li, td, b').forEach(e => next(3) || e.remove()); if (next(2)) d.body.offsetHeight; }
  if (next(2)) f.remove(); else { f.srcdoc = '<body>'; await new Promise(done => f.onload = done); if (f.contentDocument.body.offsetHeight > 200) throw 'not empty'; f.remove(); }
  if (window.gc && next(4) == 0) gc();
}
main.offsetHeight; return JSON.stringify([main.childNodes.length, seen.size, parts.length]); })()"""
SCENE = r"""(() => { document.querySelector('main').innerHTML = '<iframe id=a style="border:0;width:200px;height:100px"></iframe><iframe id=b style="border:0;width:200px;height:100px"></iframe><div style="width:50px;height:50px;background:#00f"></div>';
 for (const f of [a, b]) { f.style.display = 'block'; f.contentDocument.body.innerHTML = '<style>body{margin:0;background:#f00}</style><div style="will-change:transform;position:relative;height:300px;background:#0f0">x</div>'; } return 1; })()"""
COST = r"""(async () => { const html = '<ol>' + '<li>item <b>bold</b> <a href=#>link</a> text</li>'.repeat(5000) + '</ol>', lay = [], gone = [];
 for (let i = 0; i < 11; i++) { const f = document.createElement('iframe'); document.body.append(f); f.contentDocument.body.innerHTML = html; f.contentDocument.body.offsetHeight;
  let start = performance.now(); f.contentDocument.body.style.fontSize = '17px'; f.contentDocument.body.offsetHeight; lay.push(performance.now() - start); start = performance.now(); f.remove(); gone.push(performance.now() - start); await new Promise(done => setTimeout(done)); }
 return JSON.stringify([lay, gone].map(times => times.sort((a, b) => a - b)[4])); })()"""


@contextmanager
def served():
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *_):
            pass
    with tempfile.TemporaryDirectory() as directory:
        Path(directory, "index.html").write_text("<!doctype html><title>teardown</title><style>body{margin:0;background:#fff}</style><main></main>")
        with http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=directory)) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            yield f"http://127.0.0.1:{server.server_port}/index.html"
            server.shutdown()


def colours(browser, tab):
    """What the page shows in the places where the two frames and the box are."""
    targets = json.load(urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list", timeout=5))
    page = next(target for target in targets if target["type"] == "page")
    sock = websocket.create_connection(page["webSocketDebuggerUrl"], suppress_origin=True, timeout=20)
    try:
        sock.send(json.dumps({"id": 1, "method": "Page.captureScreenshot"}))
        while (reply := json.loads(sock.recv())).get("id") != 1:
            pass
    finally:
        sock.close()
    image = Image.open(io.BytesIO(base64.b64decode(reply["result"]["data"]))).convert("RGB")
    # A Mac's screenshot has the screen's density and colours.
    scale = image.width / browser.js(tab, "innerWidth")
    names = {(0, 1, 0): "green", (0, 0, 1): "blue", (1, 1, 1): "white", (1, 0, 0): "red"}
    pixels = [image.getpixel((round(40 * scale), round(y * scale))) for y in (25, 125, 225)]
    return [names.get(tuple(int(c > 127) for c in pixel), pixel) for pixel in pixels]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--seeds", type=int, default=12)
    args = parser.parse_args()
    with served() as url, launch(args.binary, url=url, switches=["--js-flags=--expose-gc"]) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "teardown", "the page")
        for seed in range(1, args.seeds + 1):
            browser.js(tab, "window.result = null; " + SCRIPT.replace("SEED", str(seed * 7919)).replace("PARTS", PARTS) + ".then(r => result = r, e => result = 'failed: ' + e); 1")
            result = until(lambda: browser.js(tab, "window.result"), f"seed {seed}", 60)
            assert not result.startswith("failed"), (seed, result)
            left, seen, parts = json.loads(result)
            assert left == 0 and seen == parts, result
        browser.js(tab, SCENE)
        until(lambda: colours(browser, tab) == ["green", "green", "blue"], "the frames on screen")
        browser.js(tab, "a.srcdoc = '<body style=background:#fff>'; 1")
        until(lambda: colours(browser, tab) == ["white", "green", "blue"], "the first frame empty")
        browser.js(tab, "a.remove(); 1")
        until(lambda: colours(browser, tab) == ["green", "blue", "white"], "the rest moved up")
        browser.js(tab, "b.remove(); 1")
        until(lambda: colours(browser, tab) == ["blue", "white", "white"], "only the box")
        # Not one long call: on a busy machine or with ASan it takes longer than a command may.
        browser.js(tab, "window.result = null; " + COST + ".then(r => result = r); 1")
        layout, gone = json.loads(until(lambda: browser.js(tab, "window.result"), "the cost", 120))
        print(f"teardown: {gone:.1f} ms where layout takes {layout:.1f} ms")
        assert gone < COST_LIMIT * layout, (gone, layout)


if __name__ == "__main__":
    main()
