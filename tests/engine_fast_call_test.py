#!/usr/bin/env python3
"""Check optimized JS that calls fast DOM methods inside try blocks.

  python3 tests/engine_fast_call_test.py build-source/Release/vimbrowser

V8 calls methods marked [NoAllocDirectCall], such as performance.now(), without
leaving optimized code. Inside a try block the compiled function records that
call as one to deoptimize when it throws. Every case runs hot enough for the
top compiler, both in the page and, where the method exists, in a worker.
Takes about 15 seconds. --only NAME runs one case.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import sys
import time

from engine_harness import launch

# Each case returns a function that is called repeatedly with a round number
# and a flag asking the call to throw. It returns true when the result is right.
CASES = r"""
const cases = {
  now_catch() {
    return function hot(n) {
      let sum = 0;
      for (let i = 0; i < 400; ++i) {
        try { sum += performance.now() > 0 ? 1 : 0; } catch (e) { sum = -1e9; }
      }
      return sum === 400;
    };
  },
  now_finally() {
    return function hot(n) {
      let sum = 0, done = 0;
      for (let i = 0; i < 400; ++i) {
        try { sum += performance.now() > 0 ? 1 : 0; } finally { ++done; }
      }
      return sum === 400 && done === 400;
    };
  },
  // The try block belongs to the caller of an inlined function.
  now_inlined() {
    function clock() { return performance.now(); }
    return function hot(n) {
      let sum = 0;
      for (let i = 0; i < 400; ++i) {
        try { sum += clock() > 0 ? 1 : 0; } catch (e) { sum = -1e9; }
      }
      return sum === 400;
    };
  },
  // Ordinary calls with a real handler before and after the fast call.
  mixed() {
    const steps = [x => x + 1, x => { if (x % 7 === 0) throw x; return x; }, x => x - 1];
    return function hot(n) {
      let caught = 0, sum = 0;
      for (let i = 0; i < 210; ++i) {
        try {
          sum += steps[0](i);
          sum += performance.now() > 0 ? 1 : 0;
          sum += steps[1](i);
          sum += performance.now() > 0 ? 1 : 0;
          sum += steps[2](i);
        } catch (e) { ++caught; }
      }
      return caught === 30 && sum === 210 * 211 / 2 + 210 +
          180 + 2 * (209 * 210 / 2 - 7 * 29 * 30 / 2) - 180;
    };
  },
  arc_throws() {
    const ctx = new OffscreenCanvas(16, 16).getContext("2d");
    return function hot(n, fail) {
      let caught = 0, after = 0;
      for (let i = 0; i < 100; ++i) {
        const kept = n + i;
        try {
          ctx.arc(1, 2, fail && i % 5 === 0 ? -1 : 3, 0, 1);
          ++after;
        } catch (e) {
          if (e.name !== "IndexSizeError" || kept !== n + i) return false;
          ++caught;
        }
      }
      ctx.beginPath();
      return caught === (fail ? 20 : 0) && caught + after === 100;
    };
  },
  arc_finally_throws() {
    const ctx = new OffscreenCanvas(16, 16).getContext("2d");
    function inner(radius, log) {
      try { ctx.ellipse(1, 2, radius, 3, 0, 0, 1); } finally { ++log.done; }
      ++log.after;
    }
    return function hot(n, fail) {
      const log = {done: 0, after: 0};
      let caught = 0;
      for (let i = 0; i < 100; ++i) {
        try { inner(fail && i % 5 === 0 ? -1 : 3, log); } catch (e) { ++caught; }
      }
      ctx.beginPath();
      return log.done === 100 && caught === (fail ? 20 : 0) &&
          caught + log.after === 100;
    };
  },
  // One long call, so the loop is replaced while it runs.
  replaced_loop() {
    const ctx = new OffscreenCanvas(16, 16).getContext("2d");
    let calls = 0;
    return function hot(n, fail) {
      if (calls++ % 40) return true;
      let caught = 0, after = 0;
      for (let i = 0; i < 60000; ++i) {
        try {
          ctx.arc(1, 2, fail && i % 6000 === 5999 ? -1 : 3, 0, 1);
          if (i % 50 === 0) ctx.beginPath();
          ++after;
        } catch (e) { ++caught; }
      }
      return caught === (fail ? 10 : 0) && caught + after === 60000;
    };
  },
  // The whole try statement is inlined into the hot function.
  try_inlined() {
    const ctx = new OffscreenCanvas(16, 16).getContext("2d");
    function draw(radius) {
      try { ctx.arc(1, 2, radius, 0, 1); return 1; } catch (e) { return 1000; }
    }
    return function hot(n, fail) {
      let sum = 0;
      for (let i = 0; i < 100; ++i) sum += draw(fail && i % 5 === 0 ? -1 : 3);
      ctx.beginPath();
      return sum === (fail ? 80 + 20 * 1000 : 100);
    };
  },
  // No handler in the optimized function; its caller catches.
  caught_by_caller() {
    const ctx = new OffscreenCanvas(16, 16).getContext("2d");
    function draw(radius) {
      for (let i = 0; i < 20; ++i) ctx.arc(1, 2, i === 19 ? radius : 3, 0, 1);
      return 1;
    }
    return function hot(n, fail) {
      let sum = 0;
      for (let i = 0; i < 10; ++i) {
        try { sum += draw(fail && i % 5 === 0 ? -1 : 3); } catch (e) { sum += 1000; }
      }
      ctx.beginPath();
      return sum === (fail ? 8 + 2 * 1000 : 10);
    };
  },
};
async function runCase(name) {
  const hot = cases[name]();
  const pause = () => new Promise(r => setTimeout(r, 0));
  // Compilation finishes in the background, so give it turns to install code.
  // Then throw, and warm the replacement code up as well.
  for (const fail of [false, true, false, true]) {
    const end = performance.now() + (fail ? 150 : 500);
    for (let n = 0; performance.now() < end; ++n) {
      for (let i = 0; i < 40; ++i) {
        if (!hot(n, fail)) throw Error(`${name}: wrong result, throwing=${fail}, round ${n}`);
      }
      await pause();
    }
  }
}
"""

WORKER = CASES + """
onmessage = async e => {
  try { await runCase(e.data); postMessage("ok"); } catch (x) { postMessage(String(x)); }
};
"""

PAGE = CASES + f"const workerSource = {json.dumps(WORKER)};" + r"""
window.outcome = {};
window.start = (name, inWorker) => {
  const key = name + (inWorker ? " worker" : "");
  if (!inWorker) {
    runCase(name).then(() => outcome[key] = "ok", e => outcome[key] = String(e));
    return;
  }
  const w = new Worker(URL.createObjectURL(new Blob([workerSource])));
  w.onmessage = e => { outcome[key] = e.data; w.terminate(); };
  w.onerror = e => { outcome[key] = e.message; w.terminate(); };
  w.postMessage(name);
};
document.title = "ready";
"""


def run_case(binary, name, in_worker):
    """One browser per case: a failure ends the page's process."""
    key = name + (" worker" if in_worker else "")
    with launch(binary, url="about:blank", debugging=False) as b:
        tab = b.json("tabs")["active_tabid"]
        b.js(tab, "(() => {" + PAGE + "})()")
        b.js(tab, f"start({json.dumps(name)}, {json.dumps(in_worker)})")
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            time.sleep(0.2)
            try:
                result = b.js(tab, f"window.outcome ? (outcome[{json.dumps(key)}] || '') : 'page lost'")
            except (RuntimeError, TimeoutError, ValueError) as error:
                result = f"page lost: {str(error)[:120]}"
            if result:
                log = (b.profile / "browser.log").read_text(errors="replace")
                if "Received signal" in log and result == "ok":
                    result = "a process crashed"
                return result
        return "timed out"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--only")
    args = parser.parse_args()
    names = [line.strip()[:-4] for line in CASES.splitlines()
             if line.startswith("  ") and not line.startswith("   ") and line.endswith("() {")]
    assert len(names) == 9, names
    if args.only:
        assert args.only in names, f"no such case: {args.only}"
        names = [args.only]
    runs = [(name, in_worker) for name in names for in_worker in (False, True)]
    failed = 0
    with ThreadPoolExecutor(max_workers=3) as pool:
        results = pool.map(lambda run: run_case(args.binary, *run), runs)
        for (name, in_worker), result in zip(runs, results):
            failed += result != "ok"
            print("PASS" if result == "ok" else "FAIL",
                  name + (" worker" if in_worker else ""),
                  "" if result == "ok" else result, flush=True)
    print(f"{failed} failed" if failed else "all fast call checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
