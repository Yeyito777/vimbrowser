#!/usr/bin/env python3
"""Measure what repeated resizing costs in layout time and Blink heap memory.

  python3 scripts/measure-engine-resize.py build-ci/Release/vimbrowser --control OLD_BINARY

New grid cards are laid out at 3 widths again and again, then other new ones at 4, up
to 8. Blink keeps up to 8 measured sizes for each card. "first_ms" is the median layout
time of widths the cards have not had before, "repeat_ms" of those they have.
Repeating should be faster than a first layout: if it is not, the cache is missing.
"heap" is [objects, bytes] in Chromium's own memory dump, taken after a forced GC.
"strings" is the same for the partition that has the text of nodes and lines.
"built" is the page before any resizing.

The builds run one after the other, since the times depend on the load.
"""
import argparse
from importlib.util import module_from_spec, spec_from_file_location
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

spec = spec_from_file_location("styles", Path(__file__).with_name("measure-engine-styles.py"))
styles = module_from_spec(spec)
spec.loader.exec_module(styles)

SCRIPT = r"""
const WIDTHS = [1200, 700, 1000, 820, 1100, 760, 940, 640];
const median = list => list.sort((a, b) => a - b)[list.length >> 1];
const style = document.createElement('style');
style.textContent = '.cards{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;' +
    'align-items:baseline}.cards>*{padding:4px;border:1px solid}';
document.head.append(style);
function resizeBuild(rows, words) {
  app.replaceChildren();
  app.style.width = '600px';
  const text = 'A card with a few ordinary words that wrap differently at each width. ';
  const batch = document.createDocumentFragment();
  for (let i = 0; i < rows; ++i) {
    const cards = document.createElement('div');
    cards.className = 'cards';
    for (let j = 0; j < 4; ++j)
      cards.appendChild(document.createElement('p')).textContent =
          `${i} ${text.repeat(9)}`.split(' ').slice(0, words + j).join(' ');
    batch.append(cards);
  }
  app.append(batch);
  app.hidden = false;
  return app.offsetHeight;
}
function resizeRound(count, cycles) {
  const first = [], repeat = [], heights = [];
  for (let cycle = 0; cycle < cycles; ++cycle) {
    WIDTHS.slice(0, count).forEach((width, i) => {
      const start = performance.now();
      app.style.width = width + 'px';
      const height = app.offsetHeight;
      (cycle ? repeat : first).push(performance.now() - start);
      if (height !== (heights[i] ??= height)) throw Error(`height changed at ${width}`);
    });
  }
  return JSON.stringify({first_ms: median(first), repeat_ms: median(repeat), heights});
}
"""


def measure(binary, args):
    url = styles.FIXTURE.as_uri()
    rounds = {}
    with launch(binary, url=url) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.readyState === 'complete'"), "the page", 30)
        build = f"resizeBuild({args.rows}, {args.words})"
        browser.js(tab, f"(0, eval)({json.dumps(SCRIPT)}); {build}")
        address = browser.js(tab, "location.href")
        rounds["built"] = {"heap": styles.memory_dump(browser, address)}
        for count in range(3, 9):
            result = json.loads(browser.js(tab, f"{build}; resizeRound({count}, {args.cycles})"))
            rounds[count] = result | {"heap": styles.memory_dump(browser, address)}
    return rounds


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control", help="an earlier build to compare with")
    parser.add_argument("--rows", type=int, default=400, help="rows of 4 cards")
    parser.add_argument("--words", type=int, default=30, help="words in each card")
    parser.add_argument("--cycles", type=int, default=6)
    args = parser.parse_args()
    builds = {"binary": measure(args.binary, args)}
    if args.control:
        builds["control"] = measure(args.control, args)
        for stage, result in builds["binary"].items():
            assert result.get("heights") == builds["control"][stage].get("heights"), \
                f"{stage}: page heights differ between the builds"
    report = {}
    for name, rounds in builds.items():
        for stage, result in rounds.items():
            row = {key: round(result[key], 2) for key in ("first_ms", "repeat_ms") if key in result}
            heap = result["heap"]
            row |= {"heap": heap["total"], "strings": heap["buffer"],
                    "spaces": {k: heap["spaces"].get(k) for k in ("normal-32", "normal-64",
                                                                 "normal-128")}}
            report.setdefault(str(stage), {})[name] = row
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
