#!/usr/bin/env python3
"""Check V8 in one private browser on Linux or macOS. Opt-in, about a minute.

Covers number conversions, exceptions and deoptimization across JS and Wasm,
deep stacks, collections, the CPU profiler, and worker groups that are
terminated and started again in the same renderer.

  python3 tests/engine_v8_test.py build-source/Release/vimbrowser
  python3 tests/engine_v8_test.py \\
    build-mac.noindex/Release/vimbrowser.app/Contents/MacOS/vimbrowser

Needs websocket-client, and on Linux Xvfb and python-xlib. The page and its
debugger client come from scripts/test-engine-v8.py.
"""
import argparse
import importlib.util
from pathlib import Path
import tempfile
import time

from engine_harness import MAC, launch, until

spec = importlib.util.spec_from_file_location(
    "engine_v8", Path(__file__).resolve().parents[1] / "scripts/test-engine-v8.py")
v8 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v8)

# Runs in the page and, from its source text, in every worker.
CHECKS = r"""
function makeChecks() {
  "use strict";
  function same(actual, expected, what) {
    if (!Object.is(actual, expected))
      throw Error(`${what}: ${String(actual)}, expected ${String(expected)}`);
  }
  // Decimal digits without a number conversion.
  function digits(n) {
    let text = "";
    do {
      text = "0123456789"[n % 10] + text;
      n = Math.floor(n / 10);
    } while (n);
    return text;
  }
  const literals = [
    [0, "0"], [-0, "0"], [NaN, "NaN"], [-Infinity, "-Infinity"],
    [5e-324, "5e-324"], [1.7976931348623157e308, "1.7976931348623157e+308"],
    [1e21, "1e+21"], [123456789012345680000, "123456789012345680000"],
    [1e-7, "1e-7"], [0.000001, "0.000001"], [0.1 + 0.2, "0.30000000000000004"],
    [1073741823, "1073741823"], [1073741824, "1073741824"],
    [-1073741824, "-1073741824"], [-1073741825, "-1073741825"],
    [2147483648, "2147483648"], [4294967296, "4294967296"],
    [9007199254740991, "9007199254740991"]];

  // More values than the number caches hold, so entries are replaced and the
  // caches grow, with collections between the passes.
  function numbers(passes = 3) {
    for (let pass = 0; pass < passes; ++pass) {
      for (const [value, text] of literals) {
        same("" + value, text, "literal");
        same(String(value), text, "String()");
        same(value.toString(), text, "toString()");
        same(Number(text), value === 0 ? 0 : value, "Number()");
      }
      for (let n = 256; n < 20000; ++n) {
        const text = digits(n);
        same("" + n, text, "integer");
        same(`${-n}`, "-" + text, "negative integer");
        same("" + (n + 0.5), text + ".5", "fraction");
        same("" + (n + 4294967296), digits(n + 4294967296), "large integer");
        same(Number("" + n / 7), n / 7, "round trip");
        same(parseInt(n.toString(16), 16), n, "radix");
      }
      gc();
      const list = Array.from({length: 20000}, (_, n) => n + 256);
      same(list.join("").length, 89512, "join");
      const keys = {};
      for (const n of list) keys[n + 0.25] = n;
      for (const n of list) same(keys[digits(n) + ".25"], n, "property key");
      gc();
    }
  }

  // (import "e" "f" (func (param i32) (result i32)))
  // (func (export "g") (param i32) (result i32)
  //   local.get 0 call 0 i32.const 1 i32.add)
  const module = new WebAssembly.Module(new Uint8Array([
    0,97,115,109,1,0,0,0,1,6,1,96,1,127,1,127,2,7,1,1,101,1,102,0,0,3,2,1,0,
    7,5,1,1,103,0,1,10,11,1,9,0,32,0,16,0,65,1,106,11]));
  const instantiate = f => new WebAssembly.Instance(module, {e: {f}}).exports.g;
  const tag = new WebAssembly.Tag({parameters: ["i32"]});
  let serial = 0;

  function throws() {
    for (const mode of ["collect", "deopt", "throw", "tag", "deep", "deep-throw"]) {
      // A new property and function, so every mode deoptimizes or unwinds
      // code that was optimized with only the plain path seen.
      const name = "extra" + serial++;
      const point = {[name]: 0};
      let current = "plain", caught;
      const wasm = instantiate(x => {
        if (current === "plain") return x * 2;
        const kept = [x * 2];
        if (current.startsWith("deep") && x) return outer(x - 1) * 0 + kept[0];
        gc();
        if (current === "deopt") point[name] = 0.25;
        if (current === "tag") throw new WebAssembly.Exception(tag, [x]);
        if (current.endsWith("throw")) throw Error("import" + x);
        return kept[0];
      });
      const outer = new Function("wasm", "point", `return function outer(x) {
        const kept = x + 0.5;
        return wasm(x) + kept + point.${name};
      }`)(wasm, point);
      for (let i = 0; i < 20000; ++i) same(outer(i), i * 3 + 1.5, "warm call");
      current = mode;
      for (let i = 0; i < 3; ++i) {
        const depth = mode.startsWith("deep") ? 100 : 7;
        const kept = {depth};
        if (mode === "tag" || mode.endsWith("throw")) {
          caught = undefined;
          try { outer(depth); } catch (error) { caught = error; }
          same(kept.depth, depth, "local after a throw");
          if (mode === "tag") {
            same(caught.is(tag), true, "exception tag");
            same(caught.getArg(tag, 0), depth, "exception value");
          } else {
            same(caught?.message, mode === "throw" ? "import7" : "import0", "exception");
            same(/wasm-function\[1\]/.test(caught.stack), true, "Wasm frame");
            same(/at outer /.test(caught.stack), true, "JS frame");
          }
        } else {
          same(outer(depth), depth * 3 + 1.5 + (mode === "deopt" ? 0.25 : 0), mode);
        }
      }
      if (mode === "deopt") point[name] = 0;
      current = "plain";
      for (let i = 0; i < 2000; ++i) same(outer(i), i * 3 + 1.5, "call after " + mode);
    }
  }

  // A distinct function per frame, collected and walked from the bottom.
  function deep() {
    const depth = 200;
    let probing = false, stack;
    function probe() {
      if (!probing) return;
      gc();
      const limit = Error.stackTraceLimit;
      Error.stackTraceLimit = Infinity;
      stack = Error().stack;
      Error.stackTraceLimit = limit;
      gc();
    }
    let source = "";
    for (let i = 0; i < depth; ++i) {
      source += `function level${i}(x) {
        const kept = [x + ${i}], rest = level${i + 1}(x);
        return rest + kept[0];
      }\n`;
    }
    const run = new Function("probe", source +
        `function level${depth}(x) { probe(); return x; }\nreturn level0;`)(probe);
    const expected = depth + depth * (depth - 1) / 2 + 1;
    for (let i = 0; i < 1500; ++i) same(run(1), expected, "deep call");
    probing = true;
    same(run(1), expected, "deep call across a collection");
    same(run(1.5), expected + (depth + 1) / 2, "deep call with a new type");
    const names = Array.from(stack.matchAll(/at (level\d+) /g), m => m[1]);
    same(names.join(), Array.from({length: depth + 1}, (_, i) =>
      "level" + (depth - i)).join(), "stack trace");
    // Run out of stack in JS and through Wasm, then keep going.
    const recurse = n => recurse(n + 1) + 1;
    const loop = instantiate(x => loop(x + 1));
    for (const overflow of [recurse, loop, recurse]) {
      let caught;
      try { overflow(0); } catch (error) { caught = error; }
      same(caught instanceof RangeError, true, "stack overflow");
      same(run(1), expected, "deep call after an overflow");
    }
  }

  const profiledWasm = instantiate(function profiledKernel(x) {
    let total = 0;
    for (let i = 0; i < 2000; ++i) total = (total + i * x) | 0;
    return total;
  });
  function profiledDriver(milliseconds) {
    const end = Date.now() + milliseconds;
    for (let round = 0; Date.now() < end; ++round) {
      for (let i = 0; i < 50; ++i) same(profiledWasm(i), 1999000 * i + 1, "kernel");
      if (round % 32 === 0) gc();
    }
  }
  return {numbers, throws, deep, profiledDriver,
          all() { numbers(1); throws(); deep(); }};
}
function workerBody(checks) {
  // Workers leave the Window templates of the snapshot out.
  let handled = 0;
  const target = new EventTarget();
  target.addEventListener("probe", () => ++handled);
  target.dispatchEvent(new Event("probe"));
  if (handled !== 1 || !(self instanceof EventTarget) || typeof Document !== "undefined")
    throw Error("Unexpected worker interfaces");
  onmessage = ({data}) => {
    if (data === 5) checks.all();
    if (data === 7) checks.profiledDriver(400);
    postMessage(data);
    while (data === 6) checks.all();  // Until the owner terminates it.
  };
  postMessage(42);
}
const checks = makeChecks();
const checksWorker = `() => (${workerBody})((${makeChecks})())`;
const terminate = group => group.forEach(w => w.terminate());

// Every frame gets a context with its own interfaces from the snapshot.
function frames() {
  for (let i = 0; i < 6; ++i) {
    const frame = document.body.appendChild(document.createElement("iframe"));
    const inner = frame.contentWindow, body = inner.document.body;
    check(inner.document instanceof inner.HTMLDocument);
    check(!(inner.document instanceof HTMLDocument) && inner.Node !== Node);
    check(body instanceof inner.Node && inner instanceof inner.EventTarget);
    gc();
    let handled = 0;
    body.addEventListener("probe", () => ++handled);
    body.appendChild(inner.document.createElement("p")).dispatchEvent(
      new inner.Event("probe", {bubbles: true}));
    check(handled === 1 && body.childNodes.length === 1);
    frame.remove();
  }
}
async function startBusy(group) {
  await activate(6, group);
  const errors = [];
  for (const w of group) w.onerror = e => errors.push(e.message);
  return errors;
}
async function workerCycle(count) {
  check(!workers.length);
  await spawn(count, checksWorker);
  const all = workers.splice(0);
  const busy = all.filter((_, i) => i & 1), rest = all.filter((_, i) => !(i & 1));
  const errors = await startBusy(busy);
  const finished = activate(5, rest);
  checks.numbers();
  await finished;
  terminate(busy);
  // The survivors share the renderer's code and strings with those that left.
  await activate(5, rest);
  if (errors.length) throw Error("Busy worker: " + errors[0]);
  terminate(rest);
  gc();
}
"""


def check_profile(profile, where):
    nodes = {node["id"]: node for node in profile["nodes"]}
    parents = {child: node["id"] for node in nodes.values()
               for child in node.get("children", ())}
    samples = profile["samples"]
    assert len(nodes.keys() - parents.keys()) == 1, f"{where}: more than one root"
    assert len(samples) >= 50 and len(samples) == len(profile["timeDeltas"]), len(samples)
    assert set(samples) <= nodes.keys(), f"{where}: sample without a node"
    kernels = wasm = 0
    for sample in samples:
        path = []
        while sample is not None:
            path.append(nodes[sample]["callFrame"])
            sample = parents.get(sample)
        names = [frame["functionName"] for frame in path]
        wasm += any(frame["functionName"].startswith("wasm-function") or
                    frame["url"].startswith("wasm:") for frame in path)
        if "profiledKernel" in names:
            kernels += "profiledDriver" in names[names.index("profiledKernel"):]
    assert kernels and wasm, f"{where}: {kernels} JS and {wasm} Wasm stacks"
    return len(samples)


def start_profiler(client, session=None):
    client.call("Profiler.enable", session)
    client.call("Profiler.setSamplingInterval", session, interval=250)
    client.call("Profiler.start", session)


def profiler(client):
    start_profiler(client)
    client.evaluate("checks.profiledDriver(300)")
    client.evaluate("checks.throws(); stacks()")
    client.call("HeapProfiler.collectGarbage")
    client.evaluate("checks.profiledDriver(300)")
    count = check_profile(client.call("Profiler.stop")["profile"], "page")
    client.call("Profiler.disable")

    # A second isolate, then two terminated while they are being sampled.
    client.targets.clear()
    client.call("Target.setAutoAttach", autoAttach=True, waitForDebuggerOnStart=False,
                flatten=True)
    client.evaluate("spawn(3, checksWorker)")

    def attached():
        client.evaluate("1")  # Read pending events.
        return [t["sessionId"] for t in client.targets if t["targetInfo"]["type"] == "worker"]
    sessions = until(lambda: len(attached()) == 3 and attached(), "worker sessions")
    for session in sessions:
        start_profiler(client, session)
    client.evaluate("activate(7)")
    count += check_profile(client.call("Profiler.stop", sessions[0])["profile"], "worker")
    client.evaluate("startBusy(workers).then(() => undefined)")
    time.sleep(0.3)
    client.evaluate("terminate(workers.splice(0))")
    client.call("Target.setAutoAttach", autoAttach=False, waitForDebuggerOnStart=False,
                flatten=True)
    return f"{count} samples"


def collections(client):
    def used():
        client.call("HeapProfiler.collectGarbage")
        return client.call("Runtime.getHeapUsage")["usedSize"]
    client.evaluate("grow()")
    for index in range(5):
        client.evaluate(f"refresh({index}); render(); tierup(); gc()")
        live = used()
    client.evaluate("refresh(5); retained = undefined; hot.length = 0")

    def released():
        # A compile job can keep the graph alive until it is finalized.
        freed = live - used()
        return freed > 2 << 20 and freed
    freed = until(released, "the unused graph to be freed", 20)
    return f"{freed >> 20} MiB freed"


def contexts(client):
    client.evaluate("frames()")
    frame = client.call("Page.getFrameTree")["frameTree"]["frame"]["id"]
    for index in range(3):
        world = client.call("Page.createIsolatedWorld", frameId=frame,
                            worldName=f"checks {index}")["executionContextId"]
        result = client.call("Runtime.evaluate", contextId=world, returnByValue=True, expression=
                             "typeof checks + (document instanceof Document) +"
                             " (document.body instanceof Node) +"
                             " (window instanceof EventTarget)")
        assert result["result"].get("value") == "undefinedtruetruetrue", result


def workers(client, count, rounds):
    for index in range(rounds):
        client.evaluate(f"workerCycle({count})")
        contexts(client)
        client.evaluate("properties(); checks.throws(); checks.deep()")
        if index % 2:
            time.sleep(0.5)  # Let the whole group go before the next starts.
    return f"{rounds} groups of {count}"


def reload(client):
    # Tear down a document whose workers are still running.
    client.evaluate("window.previous = true; spawn(4, checksWorker)")
    client.evaluate("startBusy(workers).then(() => undefined)")
    client.call("Page.reload")

    def loaded():
        try:
            return client.evaluate("window.readyForV8 && !window.previous")
        except RuntimeError as error:
            if "crashed" in str(error):
                raise
            return False  # The old context went away during the call.
    until(loaded, "reloaded page", 30)
    client.evaluate("checks.all(); stacks(); workerCycle(4)")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--workers", type=int, default=8, help="workers in each group")
    parser.add_argument("--rounds", type=int, default=3, help="worker groups to run")
    args = parser.parse_args()
    if args.workers < 2 or args.rounds < 1:
        parser.error("Use at least two workers and one round")

    ready = "window.readyForV8 = true;"
    assert v8.PAGE.count(ready) == 1
    with tempfile.TemporaryDirectory(prefix="vb-v8-", dir="/tmp" if MAC else None) as tmp:
        page = Path(tmp) / "v8.html"
        page.write_text(v8.PAGE.replace(ready, CHECKS + ready), encoding="utf-8")
        with launch(args.binary, url=page.as_uri(),
                    switches=["--js-flags=--expose-gc"]) as browser:
            client = v8.connect(browser.process, browser.port, page.as_uri())
            client.ws.settimeout(60)

            def evaluate(code):
                return lambda: client.evaluate(code + "; undefined")
            stages = {
                "properties, deopts and trap locations":
                    evaluate("properties(); deopt(); locations(); wasmLoops()"),
                "number conversions": evaluate("checks.numbers()"),
                "exceptions through Wasm": evaluate("checks.throws()"),
                "deep stacks": evaluate("checks.deep(); stacks()"),
                "page contexts": lambda: contexts(client),
                "collections": lambda: collections(client),
                "CPU profiler": lambda: profiler(client),
                "worker teardown and restart":
                    lambda: workers(client, args.workers, args.rounds),
                "debugger": client.check_debugger,
                "reload with running workers": lambda: reload(client),
            }
            for name, stage in stages.items():
                if MAC:
                    # The test window is never shown. Keep its page active.
                    tab = browser.json("tabs")["active_tabid"]
                    browser.ipc("tab-activity", tab, 60000)
                start = time.monotonic()
                detail = stage()
                print(f"PASS {name} ({time.monotonic() - start:.1f} s"
                      f"{', ' + detail if detail else ''})", flush=True)
            client.ws.close()
            browser.close_window()
    print("V8 browser checks passed.")


if __name__ == "__main__":
    main()
