#!/usr/bin/env python3
"""An out-of-bounds WebAssembly access throws, in pages and workers.

V8 leaves the bounds check to guard pages, so the access is a real SIGSEGV that
the renderer's signal handler has to hand to V8. Without that the tab dies.
"""

import json
import sys

from engine_harness import launch, until

TRAP = r"""
function trap() {
  // (memory 1) (func (export "f") (param i32) (result i32)
  //   (i32.load (local.get 0)))
  const bytes = new Uint8Array([
    0, 97, 115, 109, 1, 0, 0, 0, 1, 6, 1, 96, 1, 127, 1, 127, 3, 2, 1, 0,
    5, 3, 1, 0, 1, 7, 5, 1, 1, 102, 0, 0, 10, 9, 1, 7, 0, 32, 0, 40, 2, 0, 11]);
  const {f} = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
  const results = [];
  for (const address of [0, 65532, 65533, 1 << 20, -4, 0]) {
    try {
      results.push(f(address));
    } catch (error) {
      results.push(`${error instanceof WebAssembly.RuntimeError}: ${error.message}`);
    }
  }
  return results;
}
"""


def check(binary):
    fault = "true: memory access out of bounds"
    expected = [0, 0, fault, fault, fault, 0]
    with launch(binary, url="about:blank") as browser:
        tab = browser.json("tabs")["active_tabid"]
        for _ in range(2):  # The handler must stay installed after a trap.
            got = json.loads(browser.js(tab, f"(() => {{{TRAP} return JSON.stringify(trap()); }})()"))
            assert got == expected, got
        browser.js(tab, f"""(() => {{
            const source = {json.dumps(TRAP + "postMessage(JSON.stringify(trap()));")};
            const worker = new Worker(URL.createObjectURL(new Blob([source])));
            worker.onmessage = event => window.workerResult = event.data;
        }})()""")
        got = json.loads(until(lambda: browser.js(tab, "window.workerResult ?? ''"),
                               "the worker's result"))
        assert got == expected, got
    print("PASS WebAssembly traps in a page and a worker")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: engine_wasm_trap_test.py BROWSER_BINARY")
    check(sys.argv[1])
