#!/usr/bin/env python3
"""Check that optimized JS adds fractions and NaN where it has only seen integers.

  python3 tests/engine_integer_sums_test.py build-source/Release/vimbrowser

A function whose sums were all integers must still be right when a later call
passes something else and the sum is cut to 32 bits, as in `(sum + x) | 0`.
The first four cases are V8's own (bugs 493787228, 504073873 and 531503216).
Each case runs in a page and in a worker. Takes about 5 seconds.
"""
import argparse
import json
from pathlib import Path
import sys
import tempfile
import time

from engine_harness import launch

CASES = r"""
const optimize = (f, warm) => {
  %PrepareFunctionForOptimization(f);
  warm();
  %OptimizeFunctionOnNextCall(f);
};
const cases = {
  fraction_in_loop() {
    function sum(n, fraction) {
      let s = 0x87654321;
      for (let i = 0; i < n; i++) s = (s + (fraction ? 0.5 : i)) | 0;
      return s;
    }
    optimize(sum, () => { sum(10, false); sum(10, false); });
    return [sum(5, true), -2023406811];
  },
  // The same loop, compiled when the engine sees fit.
  fraction_without_help() {
    function sum(n, fraction) {
      let s = 0x87654321;
      for (let i = 0; i < n; i++) s = (s + (fraction ? 0.5 : i)) | 0;
      return s;
    }
    let bad = 0;
    for (let i = 0; i < 20000; i++) sum(100, false);
    for (let i = 0; i < 50; i++) bad += sum(5, true) !== -2023406811;
    return [bad, 0];
  },
  remainder_of_zero() {
    function rest(a, b) { a = a | 0; b = b & 0xffff; return ((a % b) + 11) | 0; }
    optimize(rest, () => { rest(0, 42); rest(123456789123, 42); });
    return [rest(0xdeadbeef, 0), 0];
  },
  undefined_to_number() {
    function f(route, stop) {
      let n = +(route ? -0x40101000 : undefined);
      if (stop) return 0;
      return (n + 0x40101000) | 0;
    }
    optimize(f, () => { f(false, true); for (let i = 0; i < 200; i++) f(true, false); });
    return [f(false, false), 0];
  },
  object_to_number() {
    let value = -0x40101000;
    const object = { valueOf() { return value; } };
    function f(route, stop) {
      let n = +(route ? -0x40101000 : object);
      if (stop) return 0;
      return (n + 0x40101000) | 0;
    }
    optimize(f, () => { f(false, true); for (let i = 0; i < 200; i++) f(true, false); });
    value = NaN;
    return [f(false, false), 0];
  },
};
const run = name => {
  try {
    const [got, want] = cases[name]();
    return Object.is(got, want) ? "" : `got ${got} instead of ${want}`;
  } catch (e) { return "threw " + e; }
};
const all = () => Object.fromEntries(Object.keys(cases).map(n => [n, run(n)]));
"""
PAGE = ("<!doctype html><title>sums</title><script>" + CASES + r"""
let worker = null, page = null;
const source = document.currentScript.textContent.split("//" + "END")[0];
new Worker(URL.createObjectURL(new Blob([source.split("let worker")[0] +
    ";postMessage(all())"]))).onmessage = e => { worker = e.data; };
page = all();
//END
</script>""")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--js-flags", default="", help="more flags for V8")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vb-sums-") as tmp:
        path = Path(tmp) / "sums.html"
        path.write_text(PAGE, encoding="utf-8")
        with launch(args.binary, url=path.as_uri(),
                    switches=["--js-flags=--allow-natives-syntax " + args.js_flags]) as browser:
            tab = browser.json("tabs")["active_tabid"]
            end = time.monotonic() + 60
            results = None
            while not results and time.monotonic() < end:
                time.sleep(.1)
                results = json.loads(browser.js(
                    tab, "JSON.stringify(typeof worker !== 'undefined' && worker && page"
                         " ? {page, worker} : null)") or "null")
    if not results:
        sys.exit("the page did not finish")
    failed = 0
    for place, cases in results.items():
        for name, error in cases.items():
            failed += bool(error)
            print("FAIL" if error else "PASS", place, name, error)
    if len(results["page"]) != 5 or failed:
        sys.exit(f"{failed} wrong")


if __name__ == "__main__":
    main()
