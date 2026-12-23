#!/usr/bin/env python3
"""Check computed styles and text geometry that many elements may share.

Linux: python3 tests/engine_style_sharing_test.py build-ci/Release/vimbrowser

The engine starts sharing finished styles once a document has styled a few
dozen elements. Every case is repeated in a large document and compared with
one copy in a small frame, where nothing is shared. The layout part resizes the
large document through many widths and compares it to a frame laid out once.
"""
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Thread

from engine_harness import launch, until

CSS = """
body { margin: 0; font: 14px/20px sans-serif; --gap: 3px; background: #fff }
.row { display: block; padding: var(--gap); color: inherit; border: 1px solid }
.warm { color: #a03010; --gap: 7px }
.cool { color: #1040a0; --gap: 5px; direction: rtl }
.grey { background: #ddd; width: 90px }
.blue { background: #3060d0; width: 90px }
.dark { background: #111 }
.move { transition: opacity 30s; opacity: 1 }
.pseudo:nth-child(odd)::before { content: "odd " attr(data-n) }
.pseudo:nth-child(even)::before { content: "even " attr(data-n) }
.wrap { display: contents }
.shadow { box-shadow: 1px 2px 3px rgba(200, 10, 10, .4); border-radius: 8px }
.fade { background: linear-gradient(currentcolor, transparent) }
a:visited { color: #808 }
"""

STYLE_CASES = {
    "inherited colour": '<div class="warm"><p class="row">x</p></div>',
    "other inherited colour": '<div class="cool"><p class="row">x</p></div>',
    "variable on the element": '<p class="row" style="--gap:11px">x</p>',
    "grey on light": '<div><p class="row grey">x</p></div>',
    "grey on dark": '<div class="dark"><p class="row grey">x</p></div>',
    "grey on blue": '<div class="blue"><p class="row grey">x</p></div>',
    "chromatic background": '<p class="row blue">x</p>',
    "link": '<a class="row" href="/never-visited">x</a>',
    "visited link": '<a class="row" href="">x</a>',
    "pseudo-elements": '<div><p class="pseudo" data-n="1">x</p>'
                       '<p class="pseudo" data-n="2">x</p></div>',
    "display contents": '<div class="wrap warm"><span>x</span></div>',
    "nested equal": '<div class="row"><div class="row"><div class="row">x</div></div></div>',
    "shadow and radius": '<p class="shadow">x</p>',
    "gradient": '<div class="warm"><p class="fade">x</p></div>',
    "transition": '<p class="move">x</p>',
    "form control": '<input value="x"><button>x</button>',
    "inert": '<div inert><p class="row">x</p></div>',
}

WORDS = "Layout keeps words together until a narrow column wraps 日本語 مرحبا them. "

LAYOUT_CASES = {
    "grid": '<div style="display:grid;grid-template-columns:1fr 2fr;gap:4px">'
            f'<div>{WORDS * 2}</div><div>{WORDS}</div></div>',
    "nested grid in flex": '<div style="display:flex"><div style="flex:1;display:grid">'
                           f'<p>{WORDS}</p></div><div style="flex:2">{WORDS * 2}</div></div>',
    "column flex": '<div style="display:flex;flex-direction:column">'
                   f'<div>{WORDS}</div><div style="align-self:center">{WORDS}</div></div>',
    "inline block": f'<div>{WORDS}<span style="display:inline-block;width:50%">{WORDS}'
                    f'</span>{WORDS}</div>',
    "table": f'<table><tr><td>{WORDS}</td><td style="height:100%"><div style="height:50%">'
             f'{WORDS}</div></td></tr></table>',
    "subgrid": '<div style="display:grid;grid-template-columns:auto 1fr"><div style='
               '"display:grid;grid-column:span 2;grid-template-columns:subgrid">'
               f'<div>{WORDS}</div><div>{WORDS}</div></div></div>',
    # The anonymous block around the first text places the absolute child.
    "split inline": '<div style="display:flex;flex-direction:column"><div>'
                    f'{WORDS}<span style="position:relative">{WORDS}<div>block</div>'
                    '<i style="position:absolute;top:0;left:0">abs</i>tail</span></div></div>',
    "hyphen and break": '<div style="display:grid;grid-template-columns:repeat(3,1fr)">'
                        '<div>extra&shy;ordinary&shy;ness</div>'
                        '<div style="overflow-wrap:anywhere">Unbreakablelongword</div>'
                        '<div style="text-align:justify">' + WORDS + '</div></div>',
}

SCRIPT = r"""
const COPIES = 16;
// The first copies are styled before sharing starts, the last ones after it.
const sample = list => [list[0], list.at(-2), list.at(-1)];
function dump(root) {
  const view = root.ownerDocument.defaultView;
  return [root, ...root.querySelectorAll('*')].map(element =>
    ['', '::before', '::first-line'].map(pseudo => {
      const style = view.getComputedStyle(element, pseudo || null);
      const values = {};
      for (const name of style) values[name] = style.getPropertyValue(name);
      values['--gap'] = style.getPropertyValue('--gap');
      return values;
    }));
}
function geometry(root) {
  const origin = root.getBoundingClientRect(), found = [];
  const add = rects => found.push([...rects].map(r =>
    [r.x - origin.x, r.y - origin.y, r.width, r.height].map(v => Math.round(v * 64) / 64)));
  const walker = root.ownerDocument.createTreeWalker(root);
  while (walker.nextNode()) {
    const node = walker.currentNode;
    if (node.nodeType === 1) { add(node.getClientRects()); continue; }
    const range = root.ownerDocument.createRange();
    range.selectNodeContents(node);
    add(range.getClientRects());
  }
  return found;
}
function difference(actual, expected, path = '') {
  if (typeof expected !== 'object' || expected === null)
    return Object.is(actual, expected) ? null : `${path}: ${actual} != ${expected}`;
  for (const key of new Set([...Object.keys(expected), ...Object.keys(actual)])) {
    const result = difference(actual[key], expected[key], `${path}/${key}`);
    if (result) return result;
  }
  return null;
}
function box(doc, html, width) {
  const element = doc.createElement('section');
  element.style.width = width + 'px';
  element.innerHTML = html;
  doc.body.append(element);
  return element;
}
// A fresh frame styles too few elements to share anything.
function reference(html, width, css = '') {
  const frame = document.createElement('iframe');
  frame.style.cssText = `width:${innerWidth}px;height:${innerHeight}px;border:0;` +
                        'position:absolute;left:0;top:0;visibility:visible';
  document.documentElement.append(frame);
  const doc = frame.contentDocument;
  doc.open();
  doc.write(`<!doctype html><base href="${location.href}"><style>${CSS}${css}</style><body>`);
  doc.close();
  return {frame, root: box(doc, html, width)};
}
function compare(name, roots, html, read, width, css = '') {
  const {frame, root} = reference(html, width, css);
  const expected = read(root);
  frame.remove();
  const errors = [];
  roots.forEach((copy, index) => {
    const result = difference(read(copy), expected);
    if (result) errors.push(`${name}, copy ${index}: ${result}`);
  });
  return errors.slice(0, 2);
}
function styleChecks() {
  const errors = [], roots = {};
  // Interleave the cases, so that similar styles compete for the same entries.
  for (let i = 0; i < COPIES; ++i)
    for (const name in STYLE_CASES)
      (roots[name] ??= []).push(box(document, STYLE_CASES[name], 300));
  const check = (label, css) => {
    for (const name in STYLE_CASES)
      errors.push(...compare(`${label}: ${name}`, sample(roots[name]), STYLE_CASES[name],
                             dump, 300, css));
  };
  check('initial');
  // Changing one element must not reach the others that had the same style.
  const last = name => roots[name].slice(-2).map(root => root.querySelector('p'));
  const rows = last('inherited colour');
  const before = dump(rows[1]);
  rows[0].style.color = 'rgb(1, 2, 3)';
  rows[0].style.setProperty('--gap', '20px');
  if (!difference(dump(rows[0]), before)) errors.push('an inline change had no effect');
  if (difference(dump(rows[1]), before)) errors.push('an inline change reached a sibling');
  rows[0].removeAttribute('style');
  check('after an inline change');
  const moving = last('transition');
  moving[0].style.opacity = '0';
  if (getComputedStyle(moving[0]).opacity <= 0) errors.push('the transition did not start');
  if (getComputedStyle(moving[1]).opacity !== '1') errors.push('a transition reached a sibling');
  moving[0].getAnimations().forEach(animation => animation.cancel());
  moving[0].removeAttribute('style');
  moving[0].getAnimations().forEach(animation => animation.cancel());
  // These rules arrive once the styles are already shared. First-line styles
  // also depend on the ancestors.
  const late = '.warm::first-line { color: #0a0 } section:has(> .cool) { font-weight: 700 }';
  document.head.insertAdjacentHTML('beforeend', `<style>${late}</style>`);
  check('after late rules', late);
  for (const name in roots) roots[name].forEach(root => root.remove());
  return errors;
}
function layoutChecks() {
  const errors = [], roots = {};
  for (let i = 0; i < 3; ++i)
    for (const name in LAYOUT_CASES)
      (roots[name] ??= []).push(box(document, LAYOUT_CASES[name], 400));
  const all = Object.values(roots).flat();
  const resize = width => {
    for (const root of all) root.style.width = width + 'px';
    document.body.offsetHeight;
  };
  for (const width of [400, 380, 350, 310, 290, 260, 240, 220, 200, 180, 400, 260, 333]) resize(width);
  const check = (label, html) => {
    for (const name in LAYOUT_CASES)
      errors.push(...compare(`${label}: ${name}`, roots[name], html(LAYOUT_CASES[name]),
                             geometry, 333));
  };
  check('after resizing', html => html);
  // Edit text that older measurements were made for, then return to a width
  // they covered.
  for (const root of all) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    while (walker.nextNode())
      walker.currentNode.data = walker.currentNode.data.replaceAll('narrow', 'very narrow');
  }
  resize(260);
  resize(333);
  check('after editing', html => html.replaceAll('narrow', 'very narrow'));
  all.forEach(root => root.remove());
  document.body.offsetHeight;
  return errors;
}
"""


def script_json(value):
    return json.dumps(value).replace("</", "<\\/")


@contextmanager
def serve():
    page = ("<!doctype html><meta charset=utf-8><title>styles</title>"
            f"<style>{CSS}</style><body><script>"
            f"const CSS={json.dumps(CSS)};"
            f"const STYLE_CASES={script_json(STYLE_CASES)};"
            f"const LAYOUT_CASES={script_json(LAYOUT_CASES)};"
            f"{SCRIPT}</script>").encode()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            found = self.path == "/"
            self.send_response(200 if found else 404)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page) if found else 0))
            self.end_headers()
            if found:
                self.wfile.write(page)

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield server.server_port
    finally:
        server.shutdown()


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    args = parser.parse_args()
    for shader in ("off", "on"):
        with serve() as port, launch(args.binary, url=f"http://127.0.0.1:{port}/",
                                     switches=[f"--vimbrowser-shader={shader}"]) as browser:
            tab = browser.json("tabs")["active_tabid"]
            until(lambda: browser.js(
                tab, "document.readyState==='complete' && typeof layoutChecks==='function'"),
                "the test page")
            background = browser.js(tab, "getComputedStyle(document.body).backgroundColor")
            assert (background == "rgb(255, 255, 255)") == (shader == "off"), background
            for name in ("styleChecks", "layoutChecks"):
                # A JSON string is not subject to the reply's array limits.
                errors = json.loads(browser.js(tab, f"JSON.stringify({name}())"))
                assert not errors, f"shader {shader}:\n" + "\n".join(errors[:20])
            print(f"shader {shader}: styles and geometry match", flush=True)


if __name__ == "__main__":
    main()
