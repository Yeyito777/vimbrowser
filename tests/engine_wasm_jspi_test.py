#!/usr/bin/env python3
"""WebAssembly.promising and WebAssembly.Suspending, in pages and workers.

A suspended call keeps its frames on a stack of its own, which the garbage
collector, exceptions, traps and stack overflows have to handle.
"""

import json
import sys

from engine_harness import launch, until

EXPECTED = {
    "deep": 3000,
    "many": [0, 100, 200, 300, 400, 500, 600, 700],
    "nested": 303,
    "rejected": "Error: late",
    "thrown": "Error: early",
    "trap": "RuntimeError: memory access out of bounds",
    "overflow": "RangeError: Maximum call stack size exceeded",
    "no suspender": "SuspendError",
    "after": 7,
}

JSPI = r"""
async function jspi() {
  // (import "m" "s" (func $s (param i32) (result i32))) (memory 1)
  // (func $f (export "f") (param i32) (result i32)
  //   (if (result i32) (local.get 0)
  //     (then (i32.add (call $f (i32.sub (local.get 0) (i32.const 1))) (i32.const 1)))
  //     (else (i32.load (call $s (local.get 0))))))
  const module = new WebAssembly.Module(new Uint8Array([
    0, 97, 115, 109, 1, 0, 0, 0, 1, 6, 1, 96, 1, 127, 1, 127,
    2, 7, 1, 1, 109, 1, 115, 0, 0, 3, 2, 1, 0, 5, 3, 1, 0, 1,
    7, 5, 1, 1, 102, 0, 1, 10, 27, 1, 25, 0, 32, 0, 4, 127, 32, 0, 65, 1,
    107, 16, 1, 65, 1, 106, 5, 32, 0, 16, 0, 40, 2, 0, 11, 11]));
  const raw = s => new WebAssembly.Instance(
    module, {m: {s: new WebAssembly.Suspending(s)}}).exports.f;
  const make = s => WebAssembly.promising(raw(s));
  const later = () => new Promise(resolve => setTimeout(resolve, 5));
  const collect = () => {
    if (typeof gc === 'function') gc();
    for (let i = 0, keep = []; i < 200000; i++) keep[i % 1000] = {i, a: [i]};
  };
  const failure = async promise => {
    try { return await promise; } catch (e) { return `${e.name}: ${e.message}`; }
  };
  const pause = async () => { await later(); collect(); await later(); return 0; };
  const results = {};

  results.deep = await make(pause)(3000);
  const f = make(pause);
  results.many = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map(i => f(i * 100)));
  const inner = make(pause);
  results.nested = 3 + await make(async () => {
    await later();
    const value = await inner(200);  // Suspends while the outer call is.
    collect();
    return value - 200;
  })(100) + 200;
  results.rejected = await failure(make(async () => { await later(); throw Error('late'); })(50));
  results.thrown = await failure(make(() => { throw Error('early'); })(50));
  results.trap = await failure(make(async () => { await later(); return 1 << 20; })(50));
  results.overflow = await failure(make(pause)(1e8));
  try { raw(pause)(1); } catch (e) { results['no suspender'] = e.constructor.name; }
  results.after = await make(pause)(7);
  return JSON.stringify(results);
}
"""


def check(binary):
    with launch(binary, url="about:blank", switches=["--js-flags=--expose-gc"]) as browser:
        tab = browser.json("tabs")["active_tabid"]
        browser.js(tab, f"(() => {{{JSPI} jspi().then(r => window.pageResult = r, e => window.pageResult = '\"' + e + '\"'); }})()")
        browser.js(tab, f"""(() => {{
            const source = {json.dumps(JSPI + "jspi().then(postMessage, e => postMessage(JSON.stringify(String(e))));")};
            const worker = new Worker(URL.createObjectURL(new Blob([source])));
            worker.onmessage = event => window.workerResult = event.data;
        }})()""")
        for where in ("page", "worker"):
            got = json.loads(until(lambda: browser.js(tab, f"window.{where}Result ?? ''"),
                                   f"the {where}'s result"))
            assert got == EXPECTED, (where, got)
    print("PASS suspended WebAssembly calls in a page and a worker")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: engine_wasm_jspi_test.py BROWSER_BINARY")
    check(sys.argv[1])
