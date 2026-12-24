#!/usr/bin/env python3
"""Check lines that contain a size container whose positioned children change.

python3 tests/engine_inline_container_test.py build-source/Release/vimbrowser

A size container updates the style of its children while it is laid out. If it is
an inline-block, the line around it is being broken at that moment. A positioned
child that comes or goes must only change the items inside the container; it once
changed those of the line as well, which stopped the renderer. After each random
change to nested inline-blocks, containers and positioned boxes, every box must
be where it is in the same document laid out from scratch.
"""
import argparse
import json
from concurrent.futures import ThreadPoolExecutor

from engine_harness import launch, until

# Each of these stopped the renderer, but for the initial letter.
CASES = r"""(() => {
const main = document.querySelector('main'), box = 'display:inline-block;container-type:size;width:90px;height:40px;position:relative';
const run = (style, inside, change) => { main.innerHTML = `<style>${style}</style><p>text <span id=box style="${box}">${inside}</span> text</p>`; main.offsetHeight; change(document.getElementById('box'), document.getElementById('abs')); main.offsetHeight; };
const child = '<b id=abs style="position:absolute"><i>x</i></b>';
run('', 'a' + child, (box, abs) => { abs.firstChild.textContent = 'yy'; abs.style.display = 'none'; });
run('', 'a' + child, (box, abs) => { abs.firstChild.textContent = 'yy'; abs.style.position = 'static'; });
run('@container (width < 85px) { #abs { display: none } }', 'a' + child, box => { box.style.width = '80px'; });
run('#box { width: 50% !important; container-type: inline-size !important } p { width: 600px } @container (width < 200px) { #abs { display: none } }', 'a' + child, box => { box.parentNode.style.width = '300px'; });
run('@container (width < 85px) { #abs::first-letter { initial-letter: 2 } }', '<div id=abs>word</div>', box => { box.style.width = '80px'; });
run('#box::first-letter { color: red } @container (width < 85px) { #abs { position: absolute } }', '<i id=abs>word</i>', box => { box.style.width = '80px'; });
return main.querySelectorAll('p').length; })()"""
TABLE = """document.querySelector('main').innerHTML = `<table><td id=cell style="appearance:textarea;container-type:size;position:relative"><marquee>c</marquee><dialog id=dialog open><textarea id=area></textarea></dialog></td></table>`;
window.done = 0; requestAnimationFrame(() => { dialog.close(); area.cols = 1; requestAnimationFrame(() => { done = 1; }); }); 1"""
RANDOM = r"""(() => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; }, pick = list => list[next(list.length)];
const main = document.querySelector('main'), names = ['ib', 'size', 'inline-size', 'rel', 'abs', 'fixed', 'wide', 'none', 'float', 'block', 'small', 'letter'];
const classes = () => [...Array(next(4))].map(() => pick(names)).join(' ');
const build = depth => { let out = ''; for (let i = 1 + next(4); i; i--) out += depth && next(5) ? `<${pick(['span', 'b', 'div', 'span'])} class="${classes()}">${build(depth - 1)}</>`.replace(/<(\w+)([^]*)<\/>$/, '<$1$2</$1>') : pick(['text ', 'more words here ', '<br>', 'x']); return out; };
const where = () => [...main.querySelectorAll('*')].map(e => { const r = e.getBoundingClientRect(); return [r.x, r.y, r.width, r.height].map(v => Math.round(v * 8)).join(); }).join(' ');
const bad = []; let steps = 0;
for (let i = 0; i < ROUNDS; i++) {
  main.innerHTML = build(4); main.style.width = '400px'; main.offsetHeight; const log = [];
  for (let k = 0; k < 6; k++) {
    for (let n = 1 + next(3); n; n--) {
      const all = [...main.querySelectorAll('*')], e = all.length ? pick(all) : main;
      log.push(pick([() => { e.classList.toggle(pick(names)); return 'class'; }, () => { const c = pick(names); e.classList.toggle(c); return c; }, () => { main.style.width = 150 + next(400) + 'px'; return 'width'; },
        () => { if (e != main) e.remove(); return 'remove'; }, () => { e.insertAdjacentHTML('beforeend', build(1)); return 'insert'; }, () => { const t = document.createTreeWalker(e, 4).nextNode(); if (t) t.data = pick(['y', 'other words ', '']); return 'text'; }])());
    }
    steps++; const now = where(), html = main.innerHTML; main.style.display = 'none'; main.offsetHeight; main.style.display = ''; const fresh = where();
    if (now != fresh) { bad.push([i, k, log.join(), html.length, html.slice(0, 700)]); break; }
  }
}
main.innerHTML = ''; return JSON.stringify({bad: bad.slice(0, 2), count: bad.length, steps}); })()"""
STYLE = """<style>body{margin:0;font:10px/12px monospace} main{position:relative} .ib{display:inline-block} .size{display:inline-block !important;container-type:size;width:90px;height:40px} .inline-size{display:inline-block !important;container-type:inline-size;width:50%}
.rel{position:relative} .abs{position:absolute} .fixed{position:fixed;top:3px} .wide{width:70%} .none{display:none} .float{float:left} .block{display:block} .small{font-size:7px} .letter::first-letter{font-size:20px}
@container (width &lt; 95px){.rel{display:none} .wide{position:absolute}} @container (width &lt; 170px){.abs{position:static} .small{position:absolute} .block{display:inline}}</style>""".replace("&lt;", "%3C")
PAGE = "data:text/html,<!doctype html><title>containers</title>" + STYLE.replace("%", "%25").replace("%253C", "%3C") + "<main></main>"


def run(binary: str, seeds: range, rounds: int) -> list[dict]:
    with launch(binary, url=PAGE) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "containers", "the page")
        if seeds.start == 1:
            assert browser.js(tab, CASES) == 1
            browser.js(tab, TABLE)
            until(lambda: browser.js(tab, "window.done") == 1, "the table")
        script = RANDOM.replace("ROUNDS", str(rounds))
        return [json.loads(browser.js(tab, script.replace("SEED", str(seed * 7919)))) for seed in seeds]


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--seeds", type=int, default=12)
    parser.add_argument("--rounds", type=int, default=60)
    args = parser.parse_args()
    parts = [range(first, min(first + 4, args.seeds + 1)) for first in range(1, args.seeds + 1, 4)]
    with ThreadPoolExecutor(3) as pool:
        results = [result for part in pool.map(lambda seeds: run(args.binary, seeds, args.rounds), parts) for result in part]
    for seed, result in enumerate(results, 1):
        assert not result["count"], (seed, result)
    print(f"inline containers: {sum(result['steps'] for result in results)} random changes, all as laid out from scratch")


if __name__ == "__main__":
    main()
