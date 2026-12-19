#!/usr/bin/env python3
"""Run fresh-profile V8 correctness, latency and isolate scaling checks.

Linux, python3-websocket and an X display are required. Example:
  xvfb-run -a python3 scripts/test-engine-v8.py build-source --runs 7 > v8.json
Use the same host with no concurrent build for both revisions. Each run gets
a new process and empty disk profile. The OS file cache is not flushed.
"""

import argparse
import json
import os
from pathlib import Path
import signal
import socket
import statistics
import subprocess
import tempfile
import time
import urllib.request

import websocket


PAGE = r"""
<!DOCTYPE html><meta charset=utf-8><title>engine-v8</title>
<body><main></main>
<script>
"use strict";
function check(ok) { if (!ok) throw Error("validation failed"); }
function bench(fn) {
  const start = performance.now();
  fn();
  return performance.now() - start;
}
const shapes = Array.from({length: 96}, (_,i) =>
  ({['s' + i]: i, n: i}));
function access(reps) {
  let total = 0;
  for (let i=0; i<reps; i++) {
    const x = shapes[i % shapes.length];
    x.n = i & 255;
    total += x.n;
  }
  check(total === reps / 256 * 32640);
}
function render() {
  const main = document.querySelector("main");
  const rows = Array.from({length: 900}, (_, i) => {
    const row = document.createElement("p");
    row.textContent = "Item " + i;
    row.dataset.id = i;
    return row;
  });
  main.replaceChildren(...rows);
  check(main.offsetHeight > 0 && main.children.length === rows.length);
  for (let i=0; i<rows.length; i+=3) rows[i].classList.toggle("active");
  check(main.querySelectorAll(".active").length === 300);
}
function js() {
  let total = 0;
  for (let i=0; i<128; i++) {
    const obj = JSON.parse(JSON.stringify({items:
      Array.from({length: 500}, (_,j) => ({id:j, value:"word"+j}))}));
    total += obj.items.filter(x => x.id%5===0).map(x=>x.value).length;
  }
  check(total === 12800);
}
function warmup() {
  const run = () => ({js_ms: bench(js), dom_ms: bench(render),
                       ic_ms: bench(() => access(256*8192))});
  return [run(), run(), run(), run(), run()];
}
function properties() {
  const proto = {get value() {return this.n + 1;}};
  const objects = shapes.map((x,i) =>
    Object.assign(Object.create(proto), {['k'+i]:i, n:i}));
  function read(o) { return o.value; }
  for (let i=0; i<20000; i++) check(read(objects[i%96]) === i%96+1);
  Object.defineProperty(proto, 'value', {get() {return this.n+2;}});
  for (let i=0; i<20000; i++) check(read(objects[i%96]) === i%96+2);
  let setters = 0;
  class Parent {
    constructor(i) { this['x'+i] = i; }
    set own(v) { setters++; }
  }
  class Child extends Parent { own = 42; }
  for (let i=0; i<12000; i++) check(new Child(i%96).own === 42);
  check(!setters);
  check(new Intl.NumberFormat("de-DE").format(1234.5) === "1.234,5");
  check(/\p{Letter}+/u.test('λ') && (2n**64n).toString().length === 20);
}
// (import "m" "f" (func (param externref) (result externref)))
// (func (export "run") (param externref) (result externref)
//   local.get 0 call 0 drop local.get 0)
const bytes = new Uint8Array([
  0,97,115,109,1,0,0,0,1,6,1,96,1,111,1,111,2,7,1,1,109,1,102,0,0,
  3,2,1,0,7,7,1,3,114,117,110,0,1,10,11,1,9,0,32,0,16,0,26,32,0,11]);
let pressure = false;
function callback(x) {
  if (pressure) {
    const a = Array.from({length: 30000}, (_,i) => ({i, x}));
    check(a.at(-1).x === x);
  }
  if (x.throw) throw x;
  return x;
}
const wasm = new WebAssembly.Instance(new WebAssembly.Module(bytes),
                                       {m:{f:callback}}).exports;
function walk(depth, x) {
  const sentinel = {x, depth};
  const result = depth ? walk(depth-1, x) : wasm.run(x);
  check(sentinel.x === result && sentinel.depth === depth);
  return result;
}
function stacks() {
  for (let i=0; i<30000; i++) check(walk(5, {i}).i === i);
  pressure = true;
  try {
    for (let i=0; i<96; i++) check(walk(40, {i}).i === i);
    const error = {throw:true};
    let caught;
    try { walk(30, error); } catch (e) { caught=e; }
    check(caught === error);
  } finally { pressure = false; }
}
// Force an OSR loop to resume in the interpreter on a shape/type change.
function deopt() {
  let total = 0;
  const values = Array.from({length:32}, (_,i) => ({v:i}));
  function sum(limit) {
    let acc = 0;
    for (let i = 0; i < limit; ++i) {
      if (i === 750000) values[0] = {extra:true, v:0.5};
      acc += values[i & 31].v;
    }
    return acc;
  }
  total += sum(1048576);
  const changed = (1048576 - 750000) / 32;
  check(total === 1048576 * 15.5 + Math.floor(changed) * 0.5);
  const buffer = new ArrayBuffer(128, {maxByteLength:256});
  const view = new Uint32Array(buffer);
  for (let i = 0; i < 200000; ++i) {
    if (i === 180000) buffer.resize(8);
    view[16] = i;
    check(view[16] === (i < 180000 ? i : undefined));
  }
}
// Export 48 distinct i32 loops. Each loop increments a local by its own
// constant, decrements the input and branches. The repeated back edges
// exercise Liftoff's tier-up budget and native Wasm optimization.
function wasmLoops() {
  const count = 48;
  const module = [0,97,115,109,1,0,0,0];
  function section(id, data) {
    module.push(id);
    let n = data.length;
    while (n >= 128) { module.push((n & 127) | 128); n >>>= 7; }
    module.push(n, ...data);
  }
  section(1, [1,96,1,127,1,127]);
  section(3, [count,...Array(count).fill(0)]);
  const names = [count], code = [count];
  for (let i = 0; i < count; ++i) {
    names.push(1, 65+i, 0, i);
    const body = [1,1,127,3,64,32,1,65,i+1,106,33,1,32,0,65,1,
                  107,34,0,13,0,11,32,1,11];
    code.push(body.length, ...body);
  }
  section(7, names);
  section(10, code);
  const bytes = new Uint8Array(module);
  let f;
  const compile = bench(() => {
    f = Object.values(new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports);
    check(f.length === count);
    f.forEach((fn,i) => check(fn(3) === 3*(i+1)));
  });
  function run() {
    for (let i=0; i<count; ++i) check(f[i](1000000) === (i+1)*1000000);
  }
  const first = bench(run);
  const warm = [bench(run),bench(run),bench(run)].sort((a,b) => a-b)[1];
  return {wasm_compile_ms:compile, wasm_first_ms:first, wasm_warm_ms:warm};
}
const workers = [];
function workerMain() {
  onmessage = () => {
    const shapes = Array.from({length:96}, (_,i) => ({['k'+i]:i, v:0}));
    let sum = 0;
    for (let i=0; i<10000; ++i) {
      const x = shapes[i%96];
      x.v = i;
      sum += x.v;
    }
    postMessage(sum);
  };
  postMessage(42);
}
function activate() {
  return Promise.all(workers.map(w => new Promise((resolve,reject) => {
    w.onmessage = e => e.data === 49995000 ? resolve() : reject(Error());
    w.onerror = e => reject(Error(e.message));
    w.postMessage(1);
  }))).then(() => true);
}
async function spawn(count) {
  const start = performance.now();
  const url = URL.createObjectURL(new Blob([workerMain.toString(),";workerMain()"],
                                         {type:"text/javascript"}));
  try {
    await Promise.all(Array.from({length:count}, () =>
      new Promise((resolve,reject) => {
        const worker = new Worker(url);
        workers.push(worker);
        worker.onmessage = e => e.data === 42 ? resolve() : reject(Error());
        worker.onerror = e => reject(Error(e.message));
      })));
  } finally { URL.revokeObjectURL(url); }
  return performance.now()-start;
}
window.readyForV8 = true;
</script>
"""


class CDP:
    def __init__(self, endpoint):
        self.ws = websocket.create_connection(endpoint, timeout=30, suppress_origin=True)
        self.serial = 0

    def call(self, method, **params):
        self.serial += 1
        self.ws.send(json.dumps(dict(method=method, params=params, id=self.serial)))
        while True:
            msg = json.loads(self.ws.recv())
            if msg.get("id") == self.serial:
                if "error" in msg:
                    raise RuntimeError(msg["error"])
                return msg["result"]

    def check_debugger(self):
        self.call("Debugger.enable")
        self.serial += 1
        request = self.serial
        expression = "(function debuggerProbe(v) { debugger; return v + 2; })(40)"
        self.ws.send(json.dumps(dict(method="Runtime.evaluate", id=request,
                                     params=dict(expression=expression))))
        paused = False
        while True:
            msg = json.loads(self.ws.recv())
            if msg.get("method") == "Debugger.paused":
                frame = msg["params"]["callFrames"][0]
                if frame["functionName"] != "debuggerProbe":
                    raise RuntimeError("Unexpected debugger stack")
                self.serial += 1
                self.ws.send(json.dumps(dict(method="Debugger.resume", id=self.serial)))
                paused = True
            if msg.get("id") == request:
                if not paused or msg["result"]["result"].get("value") != 42:
                    raise RuntimeError("Debugger pause/resume failed")
                break
        self.call("Debugger.disable")

    def evaluate(self, code):
        result = self.call("Runtime.evaluate", expression=code, awaitPromise=True,
                           returnByValue=True)
        if "exceptionDetails" in result:
            raise RuntimeError(result["exceptionDetails"])
        return result["result"].get("value")


def connect(proc, port, page):
    deadline = time.monotonic() + 20
    while proc.poll() is None and time.monotonic() < deadline:
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=2) as f:
                pages = json.load(f)
            for target in pages:
                if target["type"] == "page" and target["url"] == page:
                    client = CDP(target["webSocketDebuggerUrl"])
                    while time.monotonic() < deadline:
                        if client.evaluate("window.readyForV8"):
                            return client
                        time.sleep(0.01)
                    raise RuntimeError("Benchmark page failed to initialize")
        except OSError:
            pass
        time.sleep(0.01)
    raise RuntimeError(f"CDP startup failed (browser exit {proc.poll()})")


def renderer_private_kib(pid):
    # Worker isolates in this test live in the page's renderer. Sum over all
    # descendant renderers so spare process creation is visible in raw samples.
    pending, seen, private = [pid], set(), 0
    while pending:
        child = pending.pop()
        if child in seen:
            continue
        seen.add(child)
        folder = Path("/proc") / str(child)
        try:
            for children in folder.glob("task/*/children"):
                pending.extend(map(int, children.read_text().split()))
            if b"--type=renderer" not in (folder / "cmdline").read_bytes().split(b"\0"):
                continue
            for line in (folder / "smaps_rollup").read_text().splitlines():
                if line.startswith(("Private_Clean:", "Private_Dirty:")):
                    private += int(line.split()[1])
        except (ProcessLookupError, FileNotFoundError):
            continue
    if not private:
        raise RuntimeError("No renderer process found")
    return private


def measure(client, proc, workers):
    out = {"ready_private_KiB": renderer_private_kib(proc.pid)}
    samples = client.evaluate("warmup()")
    for key in samples[0]:
        out["first_" + key] = samples[0][key]
        out["warm_" + key] = statistics.median(s[key] for s in samples[2:])
    client.evaluate("properties(); deopt()")
    out.update(client.evaluate("wasmLoops()"))
    times = []
    for _ in range(5):
        client.evaluate("access(256*1024); render()")
        start = time.monotonic()
        client.call("HeapProfiler.collectGarbage")
        times.append((time.monotonic() - start)*1000)
    out["full_gc_cdp_ms"] = statistics.median(times)
    client.evaluate("properties()")  # Refill ICs after major GC.
    out["stack_pressure_ms"] = client.evaluate("bench(stacks)")
    client.call("Profiler.enable")
    client.call("Profiler.start")
    client.evaluate("stacks(); properties(); js()")
    profile = client.call("Profiler.stop")["profile"]
    if not profile["samples"] or not any(n["callFrame"]["functionName"] in
                                        {"walk", "callback", "stacks", "js"}
                                        for n in profile["nodes"]):
        raise RuntimeError("Profiler did not capture workload")
    client.call("Profiler.disable")
    client.call("HeapProfiler.collectGarbage")
    out["heap_used_B"] = client.call("Runtime.getHeapUsage")["usedSize"]
    out["base_private_KiB"] = renderer_private_kib(proc.pid)
    out["workers_ms"] = client.evaluate(f"spawn({workers})")
    out["workers_private_KiB"] = renderer_private_kib(proc.pid)
    out["per_worker_KiB"] = (out["workers_private_KiB"] - out["base_private_KiB"]) / workers
    client.evaluate("activate()")
    active = renderer_private_kib(proc.pid)
    out["active_per_worker_KiB"] = (active - out["base_private_KiB"]) / workers
    client.evaluate("workers.forEach(w => w.terminate()); properties()")
    client.check_debugger()
    client.evaluate("stacks()")
    return out


def run(release, workers):
    with tempfile.TemporaryDirectory(prefix="vb-v8-") as tmp:
        page = Path(tmp) / "bench.html"
        page.write_text(PAGE)
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=tmp, XDG_CONFIG_HOME=tmp,
                   VIMBROWSER_IPC=tmp+"/ipc.sock")
        start = time.monotonic()
        proc = subprocess.Popen(["./vimbrowser", "--disable-gpu", "--profile-dir="+tmp,
                                 f"--remote-debugging-port={port}", page.as_uri()],
                                cwd=release, start_new_session=True, env=env,
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            client = connect(proc, port, page.as_uri())
            startup = (time.monotonic()-start)*1000
            try:
                return dict(page_ready_ms=startup, **measure(client, proc, workers))
            finally:
                client.ws.close()
        finally:
            for sig in (signal.SIGTERM, signal.SIGKILL):
                try:
                    os.killpg(proc.pid, sig)
                except ProcessLookupError:
                    break
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    pass
            proc.wait(timeout=3)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--workers", type=int, default=32)
    args = parser.parse_args()
    if min(args.runs, args.workers) < 1:
        parser.error("runs and workers must be positive")
    release = args.build.resolve() / "Release"
    raw = [run(release, args.workers) for _ in range(args.runs)]
    median = {key: statistics.median(r[key] for r in raw) for key in raw[0]}
    sizes = {f.name: f.stat().st_size for f in release.iterdir()
             if f.name == "libcef.so" or f.suffix == ".bin"}
    print(json.dumps(dict(workers=args.workers, sizes_B=sizes, median=median,
                          samples=raw), indent=2))
