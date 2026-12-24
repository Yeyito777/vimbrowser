#!/usr/bin/env python3
"""Check that list items keep the right number while the page changes.

python3 tests/engine_list_numbers_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

A changed counter anywhere numbers every list item again, but only those that
got another number are laid out again. After random changes to lists, counters
and styles each number must then be the one the same document gets from scratch. The
markers here are as wide as their number, so their width tells it. Adding a
counter to a page with a long list must cost much less than laying it out.
"""
import argparse
import json

from engine_harness import launch, until

PAGE = "data:text/html,<!doctype html><title>lists</title><body>"
SCRIPT = r"""(() => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
const pick = list => list[next(list.length)];
const style = document.head.appendChild(document.createElement('style'));
style.textContent = `@counter-style tally { system: additive; additive-symbols: 10 "xxxxxxxxxx", 1 "x"; range: 1 200; suffix: "|"; }
 body { font: 10px/12px monospace } li, .item, details > summary { list-style: tally inside } .item { display: list-item } .inline { display: inline list-item }
 .c1::before { counter-increment: other; content: counter(other) } .c2 { counter-increment: other 2 } .two { counter-increment: list-item 2 } .set { counter-set: list-item 7 }
 .reset { counter-reset: list-item 3 } .contain { contain: style } .none { display: none } .contents { display: contents } .disc { list-style-type: disc } .outside { list-style-position: outside }`;
const classes = CLASSES;
const some = () => next(4) ? '' : pick(classes);
const item = depth => `<${'li'} class="${some()}"${next(12) ? '' : ` value="${1 + next(20)}"`}><b>t</b>${depth && !next(4) ? list(depth - 1) : ''}</li>`;
const items = depth => { let out = ''; for (let i = next(7); i >= 0; i--) out += next(9) ? item(depth) : pick(['<div class="item"><b>t</b></div>', '<p class="c2">t</p>', '<div><li><b>t</b></li></div>', '<details open><summary><b>t</b></summary></details>']); return out; };
const list = depth => { const tag = pick(['ol', 'ol', 'ol', 'ul', 'menu', 'div']); return `<${tag} class="${some()}"${tag == 'ol' ? pick(['', '', '', ' reversed', ' start="5"', ' reversed start="30"']) : ''}>${items(depth)}</${tag}>`; };
const host = document.body.appendChild(document.createElement('main'));
const where = () => [...host.querySelectorAll('b, p')].map(e => { const r = e.getBoundingClientRect(), p = e.parentNode.getBoundingClientRect(); return [Math.round((r.x - p.x) * 8), Math.round(r.y * 8), Math.round(r.width * 8)].join(); }).join(' ');
const change = () => { const all = [...host.querySelectorAll('*')], e = pick(all), li = pick([...host.querySelectorAll('li'), e]); return pick([
  () => { e.classList.toggle(pick(classes)); return 'class'; }, () => { li.classList.toggle(pick(classes)); return 'li class'; }, () => { li.remove(); return 'remove'; },
  () => { li.insertAdjacentHTML(pick(['beforebegin', 'afterend']), item(1)); return 'insert'; }, () => { li.after(li.cloneNode(true)); return 'copy'; },
  () => { host.lastElementChild.insertAdjacentHTML('beforeend', items(1)); return 'append'; }, () => { li.value = 1 + next(20); return 'value'; }, () => { li.removeAttribute('value'); return 'no value'; },
  () => { const ol = pick([...host.querySelectorAll('ol'), e]); ol.toggleAttribute('reversed'); return 'reversed'; }, () => { const ol = host.querySelector('ol'); if (ol) ol.start = 1 + next(9); return 'start'; },
  () => { host.insertAdjacentHTML('afterbegin', '<p class="c2">t</p>'); return 'counter before'; }, () => { host.insertAdjacentHTML('beforeend', '<p class="c1">t</p>' + list(1)); return 'counter after'; }])(); };
const counter = document.body.appendChild(document.createElement('p')); const bad = [], seen = {}; let hash = 5381;
for (let i = 0; i < ROUNDS; i++) {
  host.innerHTML = list(2) + list(1); where(); const log = [];
  for (let k = 0; k < 8; k++) {
    log.push(change()); if (!next(3)) log.push(change()); if (next(2)) where();
    // Some changes alone leave old numbers (start or contain in a reversed or nested list); a changed counter numbers all items again.
    counter.className = counter.className ? '' : 'c2'; const now = where(); for (let at = 0; at < now.length; at++) hash = (Math.imul(hash, 33) ^ now.charCodeAt(at)) | 0; const html = host.innerHTML;
    // Fresh boxes for the same elements; parsing the text again could nest them differently.
    host.style.display = 'none'; host.offsetTop; host.style.display = ''; const fresh = where();
    if (now != fresh) { bad.push([i, log.join(), html.length, html.slice(0, 600)]); if (!KEEP) break; }
    for (const name of log) seen[name] = 1;
  }
}
host.innerHTML = '<ol>' + '<li><b>t</b> some text <i>and more</i></li>'.repeat(4000) + '</ol><section></section>';
const time = work => { const times = []; for (let i = 0; i < 7; i++) { const start = performance.now(); work(i); host.offsetHeight; times.push(performance.now() - start); } return times.sort((a, b) => a - b)[3]; };
const all = time(i => { host.firstChild.style.lineHeight = 13 + i + 'px'; }), one = time(() => { host.lastChild.insertAdjacentHTML('beforeend', '<p class="c2">t</p>'); });
host.textContent = ''; counter.remove(); style.remove();
return JSON.stringify({bad: bad.slice(0, 3), count: bad.length, hash, seen: Object.keys(seen).length, all, one}); })()"""


CLASSES = ["c1", "c2", "two", "reset", "none", "contents", "disc", "outside", "inline"]
# Style containment on an item and counter-set next to a value attribute keep
# stale numbers in Chromium as well; those are only compared with the control.
STALE = ["contain", "set"]


def run(binary: str, rounds: int, classes: list[str], keep: bool = False) -> list[dict]:
    with launch(binary, url=PAGE) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "lists", "page")
        script = SCRIPT.replace("ROUNDS", str(rounds)).replace("CLASSES", json.dumps(classes)).replace("KEEP", str(int(keep)))
        return [json.loads(browser.js(tab, script.replace("SEED", str(seed * 7919)))) for seed in range(1, 11)]


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--control")
    parser.add_argument("--rounds", type=int, default=40)
    args = parser.parse_args()
    results = run(args.binary, args.rounds, CLASSES)
    for seed, result in enumerate(results, 1):
        assert not result["count"], (seed, result)
        assert result["seen"] >= 11, result["seen"]
    if args.control:
        new, old = ([part["hash"] for part in run(binary, args.rounds, CLASSES + STALE, True)] for binary in (args.binary, args.control))
        assert new == old, (new, old)
    one, everything = (min(result[name] for result in results) for name in ("one", "all"))
    print(f"list numbers: a counter costs {one:.1f} ms where laying out the list costs {everything:.1f} ms")
    assert one < everything / 4, (one, everything)


if __name__ == "__main__":
    main()
