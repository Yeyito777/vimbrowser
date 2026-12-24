#!/usr/bin/env python3
"""Check that boxes broken across columns always finish, within time and memory.

python3 tests/engine_endless_layout_test.py build-source/Release/vimbrowser

A row of a flex or grid container grows when an item isn't finished where the
row ends in a column. An item whose size follows from the row could then grow
with it and never finish: a tab hung on one line of HTML while its memory grew.
Every page here is one that did so, or random content of the same kind. The
memory of the tab and the time are watched while it is laid out. Rows also made
balanced columns grow in steps of 1/64 px; now few passes must find the height.
"""
import argparse
import json
import threading
import time

import psutil

from engine_harness import launch, until

SECONDS, MEGABYTES = 8, 600
WORDS = "some words of text that wrap in a narrow column "
PAGES = {
    "stretched grid item with a negative margin": '<div style="columns:2"><div style="display:grid"><div style="margin-bottom:-30px">x</div></div></div>',
    "stretched flex item with a negative margin": '<div style="columns:2"><div style="display:flex"><div style="margin-bottom:-300px">x</div><div>' + WORDS + "</div></div></div>",
    "cloned padding and a percentage": '<div style="columns:2;width:320px"><div style="display:flex"><div style="display:flex;flex-direction:column"><div style="padding:9px 0;border:2px solid;box-decoration-break:clone"><div style="height:150%">x</div></div></div></div></div>',
    "minimum height of the row": '<div style="columns:2;max-height:7px;width:471px"><div style="display:flex"><div style="display:grid;margin-bottom:-300px"><div style="display:flex;padding:9px 0;box-decoration-break:clone"><div style="min-height:100%">x</div></div></div></div></div>',
    "percentage in a grid": '<div style="columns:2;max-height:7px;width:432px"><div style="display:grid"><div style="display:flex;padding:9px 0"><div style="height:175%">x</div></div></div></div>',
    "many small steps": '<div style="columns:2;width:358px"><p>x</p><div style="display:flex"><div style="overflow:hidden">' + WORDS * 3 + '</div><div style="margin-bottom:-300px">some words</div></div></div>',
}
RANDOM = r"""(() => { const out = []; const main = document.querySelector('main'); for (let n = FIRST; n < LAST; n++) {
 let seed = n * 7919 + 13; const next = k => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % k; }; for (let i = 0; i < 5; i++) next(3); const pick = list => list[next(list.length)];
 const words = k => 'some words of text that wrap in a narrow column '.repeat(6).slice(0, 5 * k);
 const margin = () => pick(['', '', 'margin:20px 0 -8px;', 'margin-bottom:-30px;', 'margin-top:-12px;', 'margin:10px 0;', 'margin-bottom:-3px;', 'margin:30px 0 0;', 'margin-bottom:-300px;']);
 const extra = () => pick(['', '', '', 'padding:3px;', 'border:1px solid;', 'padding:9px 0;border:2px solid;box-decoration-break:clone;', 'min-height:33px;', 'height:50px;', 'max-height:20px;', 'min-height:100%;', 'height:150%;', 'break-inside:avoid;', 'break-before:column;', 'overflow:hidden;', 'align-self:flex-start;', 'align-self:flex-end;', 'align-self:center;', 'align-self:baseline;', 'aspect-ratio:1/3;', 'position:relative;top:3px;', 'margin-top:auto;']);
 const leaf = () => pick([() => words(next(20)), () => words(next(50)), () => `<span style="display:inline-block;margin:10px 0;width:30px;height:${next(60)}px"></span>${words(next(9))}`, () => `<div style="height:${next(200)}%">x</div>`, () => '', () => `<img width=20 height=${next(50)}>`, () => `<div style="height:${next(90)}px;${margin()}"></div>`])();
 const box = depth => { const style = margin() + extra(); if (depth <= 0 || next(3) == 0) return `<div style="${style}">${leaf()}</div>`; let inner = ''; for (let i = next(4); i >= 0; i--) inner += box(depth - 1);
  return `<div style="${pick(['display:flex;', 'display:flex;', 'display:flex;', 'display:flex;flex-wrap:wrap;', 'display:flex;flex-direction:column;', 'display:flex;flex-wrap:wrap-reverse;', 'display:flex;row-gap:7px;flex-wrap:wrap;', 'display:grid;', 'display:grid;grid-template-columns:1fr 1fr;', ''])}${style}">${inner}</div>`; };
 const columns = pick(['columns:2;height:1px', 'columns:3;height:5px', 'columns:2;height:20px', 'columns:3;height:90px', 'columns:2;max-height:40px', 'columns:2;max-height:7px', 'columns:3', 'columns:2']); let html = next(2) ? '' : '<p>text</p>'; for (let i = next(3); i >= 0; i--) html += box(3);
 main.innerHTML = `<section style="${columns};width:${200 + next(300)}px">${html}</section>`; main.offsetHeight; }
 main.textContent = ''; return LAST - FIRST; })()"""
# How tall the content must be: an item pushed to the next column by its margin
# isn't stretched, and balanced columns end at the lowest height that fits.
HEIGHTS = r"""(() => { const main = document.querySelector('main'); const height = (html, find) => { main.innerHTML = html; let sum = 0; for (const rect of main.querySelector(find).getClientRects()) sum += rect.height; return sum; };
 const row = '<div style="display:flex"><div>' + 'some words that wrap '.repeat(16) + '</div><div>' + 'some words that wrap '.repeat(6) + '</div></div>';
 const lowest = () => { const fits = document.querySelector('main > div').offsetHeight; for (let h = fits - 1; h > fits - 40; h--) { main.firstChild.style.height = h + 'px'; if (main.firstChild.scrollWidth <= main.firstChild.clientWidth) return [fits, h]; } return [fits, fits]; };
 const pushed = height('<div style="columns:3;height:90px;width:487px">text<div style="display:flex"><div id=i style="margin-top:80px">s</div></div></div>', '#i');
 const empty = height('<div style="columns:2;max-height:7px;width:269px"><div style="display:flex"><div id=i style="margin:10px 0"></div></div></div>', '#i');
 height('<div style="columns:2;height:138px;width:495px"><div style="display:flex;flex-wrap:wrap"><div>a</div><div style="margin:20px 0 8px;break-before:column">some words of text that wrap i</div></div><p id=i style="margin:0">next</p></div>', '#i');
 const rect = main.querySelector('#i').getBoundingClientRect(), box = main.firstChild.getBoundingClientRect(), after = [Math.round(rect.x - box.x), rect.y - box.y];
 const time = style => { const times = []; for (let i = 0; i < 9; i++) { main.innerHTML = ''; main.offsetHeight; main.innerHTML = `<div style="${style}">${row}</div>`; getComputedStyle(main.firstChild).color; const start = performance.now(); main.offsetHeight; times.push(performance.now() - start); } return times.sort((a, b) => a - b)[3]; };
 const plain = time('width:180px'), columns = time('columns:3;width:600px'); return JSON.stringify({pushed, empty, after, lowest: lowest(), plain, columns}); })()"""


def watched(browser, tab, what, script):
    """Runs the script, but gives up when it takes too much time or memory."""
    result = []

    def work():
        try:
            result.append(browser.js(tab, script))
        except Exception as error:  # Reported by the thread that waits.
            result.append(error)
    thread = threading.Thread(target=work, daemon=True)
    start = time.monotonic()
    thread.start()
    root = psutil.Process(browser.process.pid)
    while thread.is_alive():
        thread.join(0.1)
        used = 0
        for process in root.children(recursive=True):
            try:
                used = max(used, process.memory_info().rss >> 20)
            except psutil.NoSuchProcess:
                pass
        seconds = time.monotonic() - start
        if thread.is_alive() and (seconds > SECONDS or used > MEGABYTES):
            for process in root.children(recursive=True):
                try:
                    process.kill()
                except psutil.NoSuchProcess:
                    pass
            raise AssertionError(f"{what}: not finished after {seconds:.1f} s and {used} MB")
    assert not isinstance(result[0], Exception), (what, result[0])
    return result[0]


def check(binary, run):
    with launch(binary, url="about:blank") as browser:
        tab = browser.json("tabs")["active_tabid"]
        browser.js(tab, "document.open(); document.write(\"<!doctype html><title>endless</title><body style='margin:8px;font:16px/20px monospace'><main></main>\"); document.close(); 1")
        until(lambda: browser.js(tab, "document.title") == "endless", "the page")
        return run(browser, tab)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--count", type=int, default=1500, help="random pages")
    parser.add_argument("--all", action="store_true", help="go on after a page that fails")
    args = parser.parse_args()
    failed = []

    def attempt(what, script):
        try:
            return check(args.binary, lambda browser, tab: watched(browser, tab, what, script))
        except AssertionError as error:
            if not args.all:
                raise
            failed.append(str(error))
    for what, html in PAGES.items():
        attempt(what, f"document.querySelector('main').innerHTML = {json.dumps(html)}; document.body.offsetHeight")

    def random(browser, tab):
        for first in range(1, args.count + 1, 100):
            last = min(first + 100, args.count + 1)
            watched(browser, tab, f"random pages {first} to {last - 1}", RANDOM.replace("FIRST", str(first)).replace("LAST", str(last)))
    if not failed:
        check(args.binary, random)
    found = json.loads(attempt("heights", HEIGHTS) or "null")
    print(found, *failed, sep="\n")
    assert not failed
    assert found["pushed"] == 20 and found["empty"] == 0, found
    assert found["after"] == [256, 68], found  # Not past the last column.
    assert found["lowest"][0] == found["lowest"][1], found
    assert found["columns"] < 200 * max(found["plain"], 0.1), found
    print("endless layout: ok")


if __name__ == "__main__":
    main()
