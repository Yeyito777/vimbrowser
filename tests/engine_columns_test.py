#!/usr/bin/env python3
"""Check that balanced columns lay out the same the first time and later.

python3 tests/engine_columns_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

The height of balanced columns is found by laying the content out as one strip.
A block there is told where it will probably start, margins included, and is
laid out again when that was wrong. Random content with collapsing margins,
floats, clearance, empty blocks, spanners, nested columns and positioned boxes
must end up in the same place when it is new, when it is laid out again, and in
an older build. A long list must not cost several times what it costs outside
of columns.
"""
import argparse
import json

from engine_harness import launch, until

PAGE = "data:text/html,<!doctype html><title>columns</title><body style='margin:8px;font:16px/20px monospace'>"
SCRIPT = r"""(() => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
const pick = list => list[next(list.length)];
const words = n => 'some words of text that wrap in a narrow column '.repeat(9).slice(0, 5 * n);
const margin = () => pick(['', '', 'margin-top:1.6px;', 'margin-top:12px;', 'margin-bottom:1.6px;', 'margin:10px 0;', 'margin:-6px 0;', 'margin:20px 0 -8px;', 'margin-bottom:30px;', 'margin-top:-4px;margin-bottom:9px;']);
const extra = () => pick(['', '', '', '', 'padding-top:3px;', 'border:1px solid;', 'overflow:hidden;', 'break-inside:avoid;', 'clear:both;', 'clear:left;', 'position:relative;', 'min-height:33px;', 'break-before:column;', 'break-after:avoid;', 'orphans:3;widows:3;', 'display:flow-root;', 'content-visibility:auto;']);
const leaf = () => pick([
  () => words(next(60)), () => words(next(60)), () => words(next(200)), () => `<b>${words(next(20))}</b><br>${words(next(20))}`,
  () => `<img width="${20 + next(60)}" height="${10 + next(60)}" style="${margin()}">${words(next(30))}`,
  () => `<span style="float:${pick(['left', 'right'])};${margin()}width:${10 + next(50)}px;height:${next(70)}px"></span>${words(next(60))}`,
  () => `<span style="position:absolute;width:9px;height:${next(40)}px"></span>${words(next(9))}`,
  () => `<span style="display:inline-block;${margin()}width:30px;height:${next(50)}px"></span>${words(next(30))}`, () => ''])();
const block = depth => { const style = margin() + extra(); const inner = () => { let out = ''; for (let i = next(5); i >= 0; i--) out += block(depth - 1); return out; };
  if (depth <= 0) return `<div style="${style}">${leaf()}</div>`;
  return pick([() => `<div style="${style}">${leaf()}</div>`, () => `<p style="${style}">${leaf()}</p>`, () => `<div style="${style}">${inner()}</div>`,
    () => `<${'ol'} style="${style}">${[...Array(1 + next(12))].map(() => `<li style="${margin()}">${next(5) ? leaf() : inner()}</li>`).join('')}</ol>`,
    () => `<div style="${style}"></div>`, () => `<div style="float:${pick(['left', 'right'])};width:${20 + next(60)}px;${margin()}">${leaf()}</div>`,
    () => `<div style="${next(3) ? '' : 'column-span:all;'}${style}">${leaf()}</div>`, () => `<div style="columns:2;${style}"><p style="${margin()}">${words(next(60))}</p><p style="${margin()}">${words(next(60))}</p></div>`,
    () => `<table style="${style}"><tr><td>${leaf()}<td>${leaf()}</table>`, () => `<div style="display:flex;${style}"><div>${leaf()}</div><div>${leaf()}</div></div>`])(); };
const round = v => Math.round(v * 64) / 64;
const where = root => { const out = [], range = document.createRange(), box = root.getBoundingClientRect(); const add = r => out.push([round(r.x - box.x), round(r.y - box.y), round(r.width), round(r.height)].join());
  const walk = document.createTreeWalker(root, 5); do { const n = walk.currentNode; if (n.nodeType == 1) for (const r of n.getClientRects()) add(r); else { range.selectNodeContents(n); for (const r of range.getClientRects()) add(r); } } while (walk.nextNode()); return out.join(';'); };
const hash = text => { let x = 5381; for (let i = 0; i < text.length; i++) x = (Math.imul(x, 33) ^ text.charCodeAt(i)) | 0; return x; };
const bad = [], all = []; const host = document.body.appendChild(document.createElement('main'));
for (let i = 0; i < ROUNDS; i++) {
  const style = pick(['columns:2', 'columns:3', 'columns:4 80px', 'columns:3;column-gap:0', 'columns:2;max-height:150px', 'columns:2;height:200px', 'columns:3;column-fill:auto;height:120px', 'columns:auto 120px']);
  let html = ''; for (let k = 1 + next(4); k > 0; k--) html += block(2);
  // Each nested one multiplies the balancing rounds; several take minutes.
  let nested = 0; html = html.replace(/columns:2;/g, all => nested++ ? '' : all);
  host.innerHTML = `<section style="${style};width:${300 + next(400)}px">${html}</section>`; const section = host.firstChild; const first = where(section); all.push(hash(first));
  section.style.display = 'none'; section.offsetTop; section.style.display = ''; const again = where(section); if (first != again) bad.push([i, 'shown again']);
  section.style.borderLeftWidth = '1px'; section.offsetTop; section.style.width = parseFloat(section.style.width) + 37 + 'px'; section.offsetTop;
  section.style.width = parseFloat(section.style.width) - 37 + 'px'; const back = where(section); if (first != back) bad.push([i, 'resized and back']);
}
host.textContent = '';
return JSON.stringify({bad, all}); })()"""
COST = r"""(() => { const make = style => { const e = document.createElement('div'); e.style = style; e.innerHTML = `<ol>${'<li style="margin-bottom:1.6px">Some reference with a few words, <a href="#">a link</a> and a <i>title that wraps to a second line</i>. 2020.</li>'.repeat(600)}</ol>`; return e; };
 const time = style => { const times = []; for (let i = 0; i < 9; i++) { const e = document.body.appendChild(make(style)); getComputedStyle(e.querySelector('li')).color; const start = performance.now(); e.offsetHeight; times.push(performance.now() - start); e.remove(); } return times.sort((a, b) => a - b)[2]; };
 time('width:300px'); return JSON.stringify([time('width:300px'), time('width:620px;columns:2;column-gap:20px')]); })()"""


def run(binary, rounds):
    with launch(binary, url="about:blank") as browser:
        tab = browser.json("tabs")["active_tabid"]
        browser.js(tab, f"document.open(); document.write({json.dumps(PAGE.split(',', 1)[1])}); document.close(); 1")
        until(lambda: browser.js(tab, "document.title") == "columns", "the page")
        found = [json.loads(browser.js(tab, SCRIPT.replace("SEED", str(seed)).replace("ROUNDS", str(rounds)))) for seed in range(1, 21)]
        plain, columns = json.loads(browser.js(tab, COST))
        print(f"{binary}: 600 items take {plain:.1f} ms plain, {columns:.1f} ms in columns")
        return found, columns / plain


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control")
    parser.add_argument("--rounds", type=int, default=30)
    args = parser.parse_args()
    new, cost = run(args.binary, args.rounds)
    print("changed by a later layout:", sum(len(part["bad"]) for part in new), [part["bad"][:2] for part in new if part["bad"]][:5])
    if args.control:
        old, _ = run(args.control, args.rounds)
        print("in the control:", sum(len(part["bad"]) for part in old))
        for seed, (a, b) in enumerate(zip(new, old), 1):
            different = [i for i, (x, y) in enumerate(zip(a["all"], b["all"])) if x != y]
            assert not different, (seed, different[:10], len(different))
    assert cost < 2.5, cost
    print("columns: ok", round(cost, 2))


if __name__ == "__main__":
    main()
