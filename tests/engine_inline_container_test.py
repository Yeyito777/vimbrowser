#!/usr/bin/env python3
"""Check lines that contain a size container whose positioned children change.

python3 tests/engine_inline_container_test.py build-source/Release/vimbrowser

A size container updates the style of its children while it is laid out. If it is
an inline-block, the line around it is being broken at that moment. A positioned
child or first letter that comes or goes must only change the items inside the
container; it once changed those of the line as well, which stopped the
renderer. The fixed cases must also end up as when laid out from scratch. The
random changes to nested containers only have to be survived, as Blink has
unrelated differences there, in Chrome too.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor

from engine_harness import launch, until

# Each of these stopped the renderer, but for those with an initial letter or a colored first letter.
CASES = r"""(() => {
const main = document.querySelector('main'), box = 'display:inline-block;container-type:size;width:90px;height:40px;position:relative';
const where = () => [...main.querySelectorAll('p, p *')].map(e => { const r = e.getBoundingClientRect(); return [r.x, r.y, r.width, r.height].join(); }).join(' ');
const check = () => { const now = where(); main.style.display = 'none'; main.offsetHeight; main.style.display = ''; if (now != where()) throw new Error(`${main.innerHTML}: ${now}, from scratch ${where()}`); };
const run = (style, inside, change) => { main.innerHTML = `<style>${style}</style><p>text <span id=box style="${box}">${inside}</span> text</p>`; main.offsetHeight; change(document.getElementById('box'), document.getElementById('abs')); check(); };
const child = '<b id=abs style="position:absolute"><i>x</i></b>';
run('', 'a' + child, (box, abs) => { abs.firstChild.textContent = 'yy'; abs.style.display = 'none'; });
run('', 'a' + child, (box, abs) => { abs.firstChild.textContent = 'yy'; abs.style.position = 'static'; });
run('@container (width < 85px) { #abs { display: none } }', 'a' + child, box => { box.style.width = '80px'; });
run('#box { width: 50% !important; container-type: inline-size !important } p { width: 600px } @container (width < 200px) { #abs { display: none } }', 'a' + child, box => { box.parentNode.style.width = '300px'; });
run('@container (width < 85px) { #abs::first-letter { initial-letter: 2 } }', '<div id=abs>word</div>', box => { box.style.width = '80px'; });
run('#box::first-letter { color: red } @container (width < 85px) { #abs { position: absolute } }', '<i id=abs>word</i>', box => { box.style.width = '80px'; });
main.innerHTML = `<b class="size letter" id=box><div class=small><b id=inner>x</b></div>x</b>`; main.offsetHeight;
document.getElementById('box').classList.add('inline-size'); document.getElementById('inner').insertAdjacentHTML('beforeend', '<b class="letter rel inline-size"><br>x</b><b>more words here</b>'); main.offsetHeight;
return main.querySelectorAll('#inner > b').length; })()"""
TABLE = """document.querySelector('main').innerHTML = `<table><td id=cell style="appearance:textarea;container-type:size;position:relative"><marquee>c</marquee><dialog id=dialog open><textarea id=area></textarea></dialog></td></table>`;
window.done = 0; requestAnimationFrame(() => { dialog.close(); area.cols = 1; requestAnimationFrame(() => { done = 1; }); }); 1"""
RANDOM = r"""(() => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; }, pick = list => list[next(list.length)];
const main = document.querySelector('main'), names = ['ib', 'size', 'inline-size', 'rel', 'abs', 'fixed', 'wide', 'float', 'block', 'small', 'letter'];
const classes = () => [...Array(next(4))].map(() => pick(names)).join(' ');
const build = depth => { let out = ''; for (let i = 1 + next(4); i; i--) out += depth && next(5) ? `<${pick(['span', 'b', 'div', 'span'])} class="${classes()}">${build(depth - 1)}</>`.replace(/<(\w+)([^]*)<\/>$/, '<$1$2</$1>') : pick(['text ', 'more words here ', '<br>', 'x']); return out; };
let steps = 0;
for (let i = 0; i < ROUNDS; i++) {
  main.innerHTML = build(4); main.style.width = '400px'; main.offsetHeight;
  for (let k = 0; k < 6; k++) {
    for (let n = 1 + next(3); n; n--) {
      const all = [...main.querySelectorAll('*')], e = all.length ? pick(all) : main;
      pick([() => e.classList.toggle(pick(names)), () => e.classList.toggle(pick(names)), () => { main.style.width = 150 + next(400) + 'px'; },
        () => { if (e != main) e.remove(); }, () => e.insertAdjacentHTML('beforeend', build(1)), () => { const t = document.createTreeWalker(e, 4).nextNode(); if (t) t.data = pick(['y', 'other words ', '']); }])();
    }
    steps++; main.offsetHeight; if (next(2)) { main.style.display = 'none'; main.offsetHeight; main.style.display = ''; main.offsetHeight; }
  }
}
main.innerHTML = ''; return steps; })()"""
STYLE = """<style>body{margin:0;font:10px/12px monospace} main{position:relative} .ib{display:inline-block} .size{display:inline-block !important;container-type:size;width:90px;height:40px} .inline-size{display:inline-block !important;container-type:inline-size;width:50%}
.rel{position:relative} .abs{position:absolute} .fixed{position:fixed;top:3px} .wide{width:70%} .float{float:left} .block{display:block} .small{font-size:7px} .letter::first-letter{font-size:20px}
@container (width &lt; 95px){.rel{display:none} .wide{position:absolute}} @container (width &lt; 170px){.abs{position:static} .small{position:absolute} .block{display:inline}}</style>""".replace("&lt;", "%3C")
PAGE = "data:text/html,<!doctype html><title>containers</title>" + STYLE.replace("%", "%25").replace("%253C", "%3C") + "<main></main>"


def run(binary: str, seeds: range, rounds: int) -> int:
    with launch(binary, url=PAGE) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "containers", "the page")
        if seeds.start == 1:
            assert browser.js(tab, CASES) == 2
            browser.js(tab, TABLE)
            until(lambda: browser.js(tab, "window.done") == 1, "the table")
        script = RANDOM.replace("ROUNDS", str(rounds))
        return sum(browser.js(tab, script.replace("SEED", str(seed * 7919))) for seed in seeds)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--seeds", type=int, default=12)
    parser.add_argument("--rounds", type=int, default=60)
    args = parser.parse_args()
    parts = [range(first, min(first + 4, args.seeds + 1)) for first in range(1, args.seeds + 1, 4)]
    with ThreadPoolExecutor(3) as pool:
        steps = sum(pool.map(lambda seeds: run(args.binary, seeds, args.rounds), parts))
    print(f"inline containers: all fixed cases, and {steps} random changes survived")


if __name__ == "__main__":
    main()
