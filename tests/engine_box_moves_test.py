#!/usr/bin/env python3
"""Check boxes that start or stop floating or being positioned.

python3 tests/engine_box_moves_test.py build-source/Release/vimbrowser

Such a change takes the box of an element out and puts it back before the next
one. Text in an element with display: contents or in a slot may have an unnamed
inline box around it, and the box must go before that one. It was put before the
text, which stopped the renderer. Each case must also end up as when it is laid
out from scratch.
"""
import argparse

from engine_harness import launch, until

TEXT = "<span style='display:contents;color:red'>text</span>"
CASES = [  # markup, where #a is the element that changes
    f"<p id=a>a</p>{TEXT}",
    f"<b id=a>a</b>{TEXT}",
    f"x <b id=a>a</b>{TEXT}",
    f"x <b id=a>a</b>{TEXT}<div>d</div>",
    f"<div>d</div><b id=a>a</b>{TEXT}",
    f"<div>d</div><p id=a>a</p>{TEXT}<div>d</div>",
    f"<i>x <b id=a>a</b>{TEXT}</i>",
    f"<span style='display:contents;color:blue'>x <b id=a>a</b>{TEXT}</span>",
    f"<div style='display:flex'><b id=a>a</b>{TEXT}</div>",
    f"<div style='display:table'><b id=a>a</b>{TEXT}</div>",
    f"<ruby><b id=a>a</b>{TEXT}<rt>r</rt></ruby>",
    f"<b id=a>a</b><ruby style='display:contents;color:red'>text<rt>r</rt></ruby>",
    f"<div style='writing-mode:vertical-rl;text-combine-upright:all'><b id=a>a</b>{TEXT}</div>",
    f"<fieldset><b id=a>a</b>{TEXT}</fieldset>",
    f"<div style='columns:2'><p id=a>a</p>{TEXT}</div>",
    f"<b id=a>a</b><span style='display:contents;color:red'><span style='display:contents;color:blue'>text</span></span>",
]
SLOT = "text <slot></slot> text"  # shadow tree for the light children below
LIGHT = "<p id=a>a</p>slotted text"
CHANGES = ["float:left", "float:right;margin:3px", "position:absolute", "position:fixed;top:9px", "position:relative", "display:inline-block;float:left"]
SCRIPT = r"""(() => {
const cases = CASES, changes = CHANGES, bad = []; let count = 0;
const host = document.querySelector('main');
const where = root => { const out = []; const walk = n => { for (const c of n.childNodes) { if (c.nodeType == 3) { const r = document.createRange(); r.selectNodeContents(c); out.push(...[...r.getClientRects()].map(b => [b.x, b.y, b.width, b.height].join())); } else walk(c); if (c.nodeType == 1) { const b = c.getBoundingClientRect(); out.push([c.localName, b.x, b.y, b.width, b.height].join()); } } if (n.shadowRoot) walk(n.shadowRoot); }; walk(root); return out.join(' '); };
const make = (html, shadow, style) => { host.textContent = ''; const box = document.createElement('div'); if (shadow) { box.attachShadow({mode: 'open'}).innerHTML = shadow; box.style.color = 'green'; } box.innerHTML = html; host.append(box); const a = document.getElementById('a'); a.style.cssText = style; host.offsetHeight; return [box, a]; };
for (const [html, shadow] of cases) for (const from of ['', ...changes]) for (const to of ['', ...changes]) if (from != to) {
  const [box, a] = make(html, shadow, from); a.style.cssText = to; const now = where(box);
  const fresh = where(make(html, shadow, to)[0]); count++; if (now != fresh) bad.push([html, shadow, from, to, now, fresh].join(' | '));
}
host.textContent = ''; return JSON.stringify([count, bad.length, bad.slice(0, 5)]); })()"""


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    args = parser.parse_args()
    import json
    cases = [[case, ""] for case in CASES] + [[LIGHT, SLOT], [LIGHT, "<slot style='color:red'></slot>"], [LIGHT.replace("p", "b"), SLOT]]
    page = "data:text/html,<!doctype html><title>boxes</title><style>body{font:10px/12px monospace;margin:0}</style><main style='width:200px'></main>"
    with launch(args.binary, url=page) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "boxes", "the page")
        count, wrong, examples = json.loads(browser.js(tab, SCRIPT.replace("CASES", json.dumps(cases)).replace("CHANGES", json.dumps(CHANGES))))
    assert not wrong, f"{wrong} of {count} changes differ from a layout from scratch:\n" + "\n".join(examples)
    print(f"box moves: {count} changes are laid out as from scratch")


if __name__ == "__main__":
    main()
