#!/usr/bin/env python3
"""Run fresh-profile V8 correctness, latency and isolate scaling checks.

Linux, python3-websocket and an X display are required. Example:
  xvfb-run -a python3 scripts/test-engine-v8.py build-source --baseline /path/to/old-build --runs 9 > v8.json
Add --ignition for a generated controller bundle, first DOM events, debug
coverage and large bytecode tests instead of worker scaling. Use --strings
for worker property dictionaries and transient allocation pressure. Use
--jobs for concurrent Maglev, GC, dependency invalidation and worker shutdown.
For a focused trace of synchronous JS tier-up, lazy deoptimization, forced
GC and Wasm target changes, run --codegen turbofan or --codegen maglev.
These runs report trace counts and peak bytes used in individual compiler
zones. Use normal runs to measure latency without tracing overhead.
Use the same host with no concurrent build for both revisions. Each run gets
a new process and empty disk profile. The OS file cache is not flushed.
With --baseline, run paired samples in alternating order. Times include CDP
transport only where named and for page readiness. MAD is the median absolute
deviation of the raw samples. Deltas are candidate median minus baseline.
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
// Verify that the optimizer preserves Wasm trap offsets and the original JS
// location for inlined calls. This also exercises imported JS stack frames.
function locations() {
  const module = new Uint8Array([
    0,97,115,109,1,0,0,0,1,6,1,96,1,127,1,127,3,2,1,0,
    7,9,1,5,99,114,97,115,104,0,0,10,9,1,7,0,65,1,32,0,109,11]);
  const {crash} = new WebAssembly.Instance(new WebAssembly.Module(module)).exports;
  const invoke = (0,eval)("(function invoke(fn,n) {\n" +
    "  return fn(n);\n})\n//# sourceURL=vb-v8-locations.js");
  for (let i = 0; i < 250000; ++i) check(invoke(crash, 1) === 1);
  let caught = false;
  try {
    invoke(crash, 0);
  } catch (e) {
    check(e instanceof WebAssembly.RuntimeError);
    check(e.stack.includes("wasm-function[0]:0x" + (module.length-2).toString(16)));
    check(e.stack.includes("vb-v8-locations.js:2:"));
    caught = true;
  }
  check(caught);
}
// Exercise concurrent tiering across many small hot loops and re-enter
// optimized code after a collection. Each function has distinct source.
const hot = [];
function tierup() {
  if (!hot.length) {
    for (let n = 1; n <= 128; ++n) {
      hot.push(new Function("a", "let sum = 0; for (let i=0; i<65536; ++i)" +
                           " sum += a[i & 31] + " + n + "; return sum;"));
    }
  }
  const data = Array.from({length:32}, (_, i) => i);
  for (let n = 1; n <= hot.length; ++n) {
    check(hot[n-1](data) === (15.5+n)*65536);
  }
}
// Keep an old-to-young graph with pointer cycles live across repeated major
// collections, including ephemerons and typed-array backing stores.
let retained;
function grow() {
  const nodes = Array.from({length:64000}, (_, i) => ({i, child:null, next:null}));
  const edges = new WeakMap();
  for (let i=0; i<nodes.length; ++i) {
    nodes[i].next = nodes[(i+1)%nodes.length];
    if (!(i&7)) edges.set(nodes[i], new Uint32Array([i, i+1]));
  }
  retained = {nodes, edges};
}
function refresh(round) {
  const {nodes,edges} = retained;
  for (let i=0; i<nodes.length; ++i) {
    const n = nodes[i];
    check(n.next === nodes[(i+1)%nodes.length]);
    if (!(i&7)) check(edges.get(n)[1] === i+1);
    if (round) check(n.child.parent === n && n.child.epoch === round-1);
    n.child = {parent:n, epoch:round};
  }
}
const workers = [];
function workerMain() {
  let records;
  onmessage = event => {
    if (event.data === 3 || event.data === 4) {
      if (event.data === 3) {
        records = Object.create(null);
        for (let i = 0; i < 16000; ++i) records["record_id_" + i] = i;
      }
      // Force many young allocations after growing the string table.
      // Keep the original dictionary live while looking up equal keys
      // from independently parsed strings after the collections.
      for (let j = 0; j < 48; j++) {
        const batch = Array.from({length: 2048}, (_, i) => ({i, j}));
        if (batch[2047].j !== j) throw Error("lost batch");
      }
      const names = JSON.parse(JSON.stringify(Object.keys(records)));
      if (names.length !== 16000) throw Error("missing property names");
      for (let i = 0; i < names.length; i++) {
        if (records[names[i]] !== i || records["record_id_" + i] !== i) {
          throw Error("string table mismatch");
        }
      }
      postMessage(event.data);
      return;
    }
    if (event.data === 2) {
      for (let i = 0; i < 16; ++i) {
        const f = new Function("let n=0; for(let j=0; j<65536; ++j)" +
                               " n+=(j&7)+" + i + "; return n;");
        if (f() !== (3.5+i)*65536) throw Error("tier-up mismatch");
      }
      postMessage(2);
      return;
    }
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
function activate(mode=1, group=workers) {
  return Promise.all(group.map(w => new Promise((resolve,reject) => {
    w.onmessage = e => e.data === (mode === 1 ? 49995000 : mode) ? resolve() : reject(Error());
    w.onerror = e => reject(Error(e.message));
    w.postMessage(mode);
  }))).then(() => true);
}
async function spawn(count, entry=workerMain) {
  const start = performance.now();
  const url = URL.createObjectURL(new Blob(["(", entry.toString(), ")()"],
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


def ignition_page(count=1800):
    # Generate before launching the renderer. Each controller is a separate
    # source range, so calling render for the first time triggers many lazy
    # compilations even though the source is loaded as a single bundle.
    module = """
(function moduleINDEX() {
  const id = INDEX, state = {count: id, label: "Item INDEX", done: false};
  function renderINDEX(delta) {
    const old = state.count;
    if (delta < 0) throw RangeError(state.label);
    state.count = old + delta;
    state.done = (state.count % 3) === 0;
    return (state.done ? "+" : "-") + state.label + ":" + state.count;
  }
  function changeINDEX(event) {
    const node = event.currentTarget;
    if (node.dataset.id !== String(id)) throw Error("wrong target");
    node.textContent = renderINDEX(event.detail?.delta ?? 1);
    node.classList.toggle("done", state.done);
  }
  controllers.push({render: renderINDEX, change: changeINDEX});
})();
"""
    return IGNITION_PAGE.replace("COUNT", str(count)).replace(
        "BUNDLE", "".join(module.replace("INDEX", str(i)) for i in range(count)))


def mixed_script():
    # An external classic script is eligible for Blink's streaming compiler.
    # Mix eager literals, valid asm.js and JS fallback in one batch. Keep
    # callbacks alive across GC to check that none depends on job scratch.
    module = """
(function makeINDEX(seed) {
  const row = {a: seed, b: 1, c: 2, d: 3, e: 4, f: 5};
  const a = row.a, b = a, c = b;
  let x = a, y = b, z = c;
  if (seed & 1) {
    x += row.b;
    y = x + row.c;
  } else {
    z = y + row.d;
    x = z + row.e;
  }
  mixed.push(function readINDEX() {
    return x + y + z + row.f + row.a - seed;
  });
})(INDEX);
"""
    return ("window.mixed = [];\n" +
            "".join(module.replace("INDEX", str(i)) for i in range(160)) +
            """
mixed.push((function validated(stdlib, foreign, heap) {
  "use asm";
  function answer() { return 42; }
  return answer;
})(window, {}, new ArrayBuffer(65536)));
mixed.push((function fallback() {
  "use asm";
  return () => 43;
})());
""" +
            "".join(module.replace("INDEX", str(i)) for i in range(160, 320)))


IGNITION_PAGE = r"""
<!DOCTYPE html><meta charset=utf-8><title>Ignition</title>
<body><main></main>
<script type="text/plain" id="source">"use strict";
BUNDLE
//# sourceURL=controllers.js
</script>
<script>
"use strict";
const count = COUNT, controllers = [], nodes = [];
function check(ok) { if (!ok) throw Error("validation failed"); }
function bench(fn) {
  const start = performance.now();
  fn();
  return performance.now() - start;
}
function expected(i, delta) {
  return ((i+delta)%3 ? "-" : "+") + "Item " + i + ":" + (i+delta);
}
function load() {
  const script = document.createElement("script");
  script.textContent = document.querySelector("#source").textContent;
  const elapsed = bench(() => document.head.append(script));
  check(controllers.length === count);
  return elapsed;
}
function render(step) {
  const labels = new Array(count);
  const elapsed = bench(() => {
    for (let i = 0; i < count; i++) labels[i] = controllers[i].render(1);
  });
  for (let i = 0; i < count; i++) check(labels[i] === expected(i, step));
  return elapsed;
}
function attach() {
  const fragment = document.createDocumentFragment();
  for (let i = 0; i < count; i++) {
    const node = document.createElement("button");
    node.dataset.id = String(i);
    node.addEventListener("change", controllers[i].change);
    fragment.append(node);
    nodes.push(node);
  }
  document.querySelector("main").append(fragment);
  document.body.offsetHeight;
}
function dispatch(step) {
  const elapsed = bench(() => {
    const event = new CustomEvent("change", {detail: {delta: 2}});
    for (const node of nodes) node.dispatchEvent(event);
  });
  for (let i = 0; i < count; i++) {
    const node = nodes[i];
    check(node.textContent === expected(i, step));
    check(node.classList.contains("done") === ((i+step)%3 === 0));
  }
  return elapsed;
}
function positions() {
  try {
    controllers[42].render(-1);
    throw Error("missed exception");
  } catch(e) {
    check(e instanceof RangeError && e.message === "Item 42");
    check(/render42 .*controllers\.js:\d+:\d+/.test(e.stack));
  }
}
function loadMixed() {
  return new Promise((resolve, reject) => {
    const script = document.createElement("script");
    script.src = "mixed.js";
    script.onload = () => resolve();
    script.onerror = () => reject(Error("mixed script load failed"));
    document.head.append(script);
  });
}
function verifyMixed() {
  check(mixed.length === 322 && mixed[160]() === 42 && mixed[161]() === 43);
  for (let i = 0; i < 320; i++) {
    const fn = mixed[i < 160 ? i : i + 2];
    check(fn() === 3*i + (i & 1 ? 9 : 15));
  }
}
// Trigger optimized handlers and OSR with more live values than one
// machine word. Try both sides of the register operand width boundary.
function liveness() {
  for (const count of [62, 65, 270]) {
    const regs = Array.from({length:count}, (_, i) => "v" + i);
    const fn = new Function("x", "callback", `
      let ${regs.map((v,i) => v + "=x+" + i).join(",")};
      let total = 0;
      for (let i = 0; i < 4; ++i) {
        try {
          total += callback(x, i);
        } catch (e) {
          return ${regs.join("+")} + total + e;
        } finally {
          total++;
        }
      }
      return total + ${regs.join("+")};`);
    const cb = (x,i) => {
      if (x < 0 && i === 2) throw 42;
      return i;
    };
    const base = count * (count - 1) / 2;
    for (let i = 0; i < 18000; i++) {
      const x = i === 14000 ? -1 : i;
      check(fn(x, cb) === base + count*x + (x < 0 ? 45 : 10));
    }
  }
  // More than four nested loops force the analysis stack to spill. Resume
  // the generator inside each innermost loop and across a finally edge.
  function* nested(seed) {
    let n = seed;
    try {
      for (let i=0; i<2; i++)
        for (let j=0; j<2; j++)
          for (let k=0; k<2; k++)
            for (let l=0; l<2; l++)
              for (let m=0; m<2; m++)
                yield n++;
    } finally {
      yield n;
    }
  }
  for (let i=0; i<10000; i++) {
    const iter = nested(i);
    for (let n=0; n<32; n++) check(iter.next().value === i+n);
    check(iter.next().value === i+32 && iter.next().done);
    if (!(i&31)) {
      const early = nested(i);
      check(early.next().value === i && early.return(0).value === i+1);
      check(early.next().done);
    }
  }
}
// Keep objects, doubles and loop phis live across opaque calls. The caller
// drops its references before the rare exception and optional forced GC.
function registerPressure() {
  const names = Array.from({length: 40}, (_, i) => "v" + i);
  const init = names.map((v,i) => v + "=refs[" + i + "]").join(",");
  const doubles = names.map((v,i) => "d" + i + "=" + v + ".n+0.25").join(",");
  const load = names.map((v,i) => v + ".n+d" + i).join("+");
  const work = new Function("refs", "call", "i", `
    const ${init};
    let ${doubles};
    let x = 0;
    for (let j = 0; j < 5; ++j) {
      try {
        x += call(refs, i, j);
      } catch (e) {
        return e + x + ${load};
      }
      ${names.map((_,i) => "d" + i + " += 0.25;").join("")}
    }
    return x + ${load};`);
  function callback(refs, i, j) {
    refs.length = 0;
    if (i === 14000 && j === 3) {
      if (typeof gc === "function") gc();
      throw 42;
    }
    return j;
  }
  for (let i = 0; i < 18000; ++i) {
    const refs = names.map((_, k) => ({n: i + k}));
    const sum = names.length * (2*i + names.length - 1 + 0.25);
    const extra = i === 14000 ? 45 + 3*10 : 10 + 5*10;
    check(work(refs, callback, i) === sum + extra);
  }
}
// Escape analysis can represent a nested object or arguments backing
// store entirely in deopt metadata. Materialize them on a cold edge.
function deoptState() {
  function escape(flag, x, ...tail) {
    const item = {x, y: x + 0.5};
    const label = "prefix-long-enough-" + x + "-suffix";
    const box = {item, pair: {again: item, label}, tail};
    if (flag) return {box, item, label, args: arguments, tail};
    return box.item.x + box.pair.again.y + arguments.length + tail.length;
  }
  function caller(i, flag) { return escape(flag, i, i + 1, i + 2); }
  for (let i = 0; i < 24000; ++i) check(caller(i, false) === 2*i + 6.5);
  const out = caller(42, true);
  check(out.box.item === out.item && out.box.pair.again === out.item);
  check(out.item.x === 42 && out.item.y === 42.5);
  check(out.label === "prefix-long-enough-42-suffix" && out.box.pair.label === out.label);
  check(out.tail === out.box.tail && out.tail.length === 2 && out.tail[0] === 43);
  check(out.args[0] && out.args[1] === 42 && out.args[3] === 44 && out.args.length === 4);
}
// A hot indirect call must honor target changes after speculative Wasm
// inlining. Also verify the null trap and recovery on the same instance.
function wasmTargets() {
  const bytes = new Uint8Array([
    0,97,115,109,1,0,0,0,
    1,6,1,96,1,127,1,127,
    3,4,3,0,0,0,
    4,4,1,112,0,1,
    7,19,3,3,114,117,110,0,2,3,115,117,98,0,1,3,116,97,98,1,0,
    9,7,1,0,65,0,11,1,0,
    10,27,3,7,0,32,0,65,1,106,11,7,0,32,0,65,1,107,11,
    9,0,32,0,65,0,17,0,0,11
  ]);
  const {run,sub,tab}=new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
  const add=tab.get(0);
  for(let i=0;i<1000000;i++) check(run(i)===i+1);
  tab.set(0,sub);
  for(let i=0;i<100000;i++) check(run(i)===i-1);
  tab.set(0,null);
  let trapped=false;
  try{run(42)}catch(e){trapped=e instanceof WebAssembly.RuntimeError}
  check(trapped);
  tab.set(0,add);
  check(run(41)===42);
}

// Cross multiple safepoint chunks and keep the calls polymorphic. Mutate a
// prototype on the last callback while the optimized frame is suspended.
// The resumed frame must see the new value and must not replay any call.
function safepoints() {
  const count = 320;
  const body = Array.from({length:count}, (_,i) => "s += cb(" + i + ");").join("");
  const proto = {n: 1};
  const run = new Function("cell",
    "return function patchSafepoints(cb) {let s = cell.n;" + body +
    "return s + cell.n;}")(Object.create(proto));
  const targets = Array.from({length:6}, (_,i) => new Function("x", "return x+" + i));
  const expected = count*(count-1)/2;
  for (let i = 0; i < 12000; ++i) {
    const k = i%targets.length;
    check(run(targets[k]) === 2 + expected + count*k);
  }
  let calls = 0;
  check(run(x => {
    check(x === calls++);
    if (x === count-1) {
      proto.n = 42;
      if (typeof gc === "function") gc();
    }
    return x;
  }) === 1 + expected + 42);
  check(calls === count);
  check(run(x => x === count-1 ? "last" : x) === (42+expected-count+1) + "last42");
}

// Force reification of a long list of distinct numeric literals. The
// cold call returns to a frame that still needs every value in order.
function literalSlots() {
  const names = Array.from({length: 320}, (_,i) => "slot" + i);
  const slots = names.map((name,i) => name + "=" + (i+0.25)).join(",");
  const proto = {n: 0};
  const run = new Function("cell", "return function restoreSlots(read) {const " +
    slots + "; if (read() !== cell.n) return [" + names.join(",") +
    "]; return slot0;}")(Object.create(proto));
  const readers = Array.from({length:6}, (_,i) => new Function("return 0; //" + i));
  for (let i = 0; i < 12000; ++i) check(run(readers[i%readers.length]) === 0.25);
  const result = run(() => {
    proto.n = 1;
    if (typeof gc === "function") gc();
    return 0;
  });
  check(result.length === names.length && result.every((value,i) => value === i+0.25));
}
// Nested joins with writes through a possible alias, repeated predecessors
// with identical stores, and edges that do not modify either memory location.
function snapshotBranches(a, b, u, v, mode) {
  let sum = 0;
  for (let i = 0; i < 6; ++i) {
    const before = a.x;
    for (let j = 0; j < 7; ++j) {
      const slot = j & 1;
      const saved = u[slot];
      if ((mode + i + j) % 5 === 0) continue;
      if ((mode & 4) && j === 4) break;
      if ((mode + j) & 8) {
        a.x = before + j;
        v[slot] = saved + 3;
      } else if ((mode + i) & 1) {
        a.x = before + j;
        v[slot] = saved + 3;
      }
      if (mode & 16) b.x += saved;
      sum += a.x + u[slot] + b.x;
    }
    sum += a.x + u[0] + u[1];
  }
  return sum;
}
function snapshotChecks(expected) {
  for (let i = 0; i < 20000; ++i) {
    const mode = i & 31;
    const a = {x: 1}, b = mode & 1 ? a : {x: 2};
    const u = new Int32Array([3, 5]);
    const v = mode & 2 ? new Int32Array(u.buffer) : new Int32Array(2);
    check(snapshotBranches(a, b, u, v, mode) === expected[mode]);
  }
}
async function boundaries() {
  // Parser constants must have canonical identities in both source encodings.
  const chars = Array.from({length: 128}, (_, i) => String.fromCharCode(i));
  for (const suffix of ["", "漢"]) {
    const src = JSON.stringify([...chars, "", suffix]);
    check(JSON.stringify(new Function("return " + src)()) === src);
    const method = new Function("p", String.raw`
      const local = 13;
      class Child extends Object {
        constru\u0063tor() { super(); }
        #v = argumentsValue();
        async *values() { yield this.#v; }
      }
      function argumentsValue() { return ev\u0061l("local"); }
      return [Object.getPrototypeOf({__pr\u006fto__:p}), new Child(), "${suffix}"];
    `);
    const proto = {}, [actual, child, value] = method(proto);
    check(actual === proto && value === suffix);
    check((await child.values().next()).value === 13);
    for (const body of ['"use strict"; let arguments;', '"use strict"; let eval;',
                        'return {__proto__:null, "__proto__":null};']) {
      let failed = false;
      try { new Function(body + "//" + suffix); }
      catch (e) { failed = e instanceof SyntaxError; }
      check(failed);
    }
  }

  // Cross both constant-pool widths and the extra-wide forward jump.
  const n = 65550, parts = [];
  for (let i = 0; i < n; i++) parts.push("a.push('item" + i + "');");
  const wide = new Function("a", "skip", "if (!skip) {" + parts.join("") +
                            "} return a.length;");
  const a = [];
  check(wide(a, true) === 0 && wide(a, false) === n);
  for (let i = 0; i < n; i++) check(a[i] === "item" + i);

  // A dense switch requires a contiguous table beyond the first slice.
  const cases = Array.from({length: 400}, (_, i) => "case " + i + ":return " + i);
  const choose = new Function("n", "switch(n) {" + cases.join(";") + "} return -1;");
  for (let i = 0; i < 401; i++) check(choose(i) === (i < 400 ? i : -1));

  const args = Array.from({length: 370}, (_, i) => "v" + i);
  const call = new Function("f", "x", "let " + args.map((v,i) => v+"=x+"+i).join(",") +
                           "; return f(" + args.reverse().join(",") + ");");
  check(call((...values) => values.every((v,i) => v === 379-i), 10));

  const asm = new Function("stdlib", "foreign", "heap",
    '"use asm"; function add(x,y){x=x|0;y=y|0;return (x+y)|0} return add;');
  check(asm(window, {}, new ArrayBuffer(65536))(40, 2) === 42);
  const fallback = new Function('"use asm"; return () => "ordinary JS";');
  check(fallback()() === "ordinary JS");

  class Base { get answer() { return 20; } }
  class Sub extends Base {
    async *answers(xs) {
      for (const x of xs) {
        try {
          try {
            if (x < 0) throw x;
            yield (await Promise.resolve(x)) + super.answer + super.answer;
          } catch (v) { throw -v; }
        } catch (v) { yield v; }
        finally { this.index = (this.index ?? 0) + 1; }
      }
    }
  }
  const sub = new Sub(), results = [];
  for await (const value of sub.answers([2, -3, 5])) results.push(value);
  check(results.join() === "42,3,45" && sub.index === 3);
  const sloppy = new Function("v", "with (v) { return eval('a + b') }");
  check(sloppy({a: 20, b: 22}) === 42);
}
window.readyForV8 = true;
</script>
"""


def check_snapshots(client):
    # Independent scalar model of the potentially aliased JS loads and stores.
    expected = []
    for mode in range(32):
        x, y, slots, total = 1, 2, [3, 5], 0
        for i in range(6):
            before = x
            for j in range(7):
                if (mode + i + j) % 5 == 0:
                    continue
                if mode & 4 and j == 4:
                    break
                saved = slots[j % 2]
                if (mode + j) & 8 or (mode + i) & 1:
                    x = before + j
                    if mode & 2:
                        slots[j % 2] += 3
                if mode & 16:
                    if mode & 1:
                        x += saved
                    else:
                        y += saved
                total += x + slots[j % 2] + (x if mode & 1 else y)
            total += x + sum(slots)
        expected.append(total)
    client.evaluate(f"snapshotChecks({json.dumps(expected)})")


def measure_ignition(client, browser):
    out = {"ready_private_KiB": renderer_private_kib(browser)}
    client.call("Performance.enable")

    def compile_time():
        metrics = client.call("Performance.getMetrics")["metrics"]
        return next(m["value"] for m in metrics if m["name"] == "V8CompileDuration")

    before = compile_time()
    out["bundle_ms"] = client.evaluate("load()")
    out["lazy_first_ms"] = client.evaluate("render(1)")
    out["lazy_repeat_ms"] = client.evaluate("render(2)")
    client.evaluate("attach()")
    out["event_first_ms"] = client.evaluate("dispatch(4)")
    out["event_warm_ms"] = statistics.median(
        client.evaluate(f"dispatch({step})") for step in range(6, 16, 2))
    out["compile_ms"] = (compile_time() - before)*1000
    client.call("Performance.disable")
    out["first_use_ms"] = out["bundle_ms"] + out["lazy_first_ms"] + out["event_first_ms"]
    out["active_private_KiB"] = renderer_private_kib(browser)
    start = time.monotonic()
    client.call("HeapProfiler.collectGarbage")
    out["full_gc_cdp_ms"] = (time.monotonic() - start)*1000
    out["heap_used_B"] = client.call("Runtime.getHeapUsage")["usedSize"]
    out["retained_private_KiB"] = renderer_private_kib(browser)
    # Verify source positions on lazy recompilation, then force debugger and
    # precise coverage instrumentation after the timed passes have finished.
    client.evaluate("positions()")
    client.check_debugger()
    client.call("Profiler.enable")
    client.call("Profiler.startPreciseCoverage", callCount=True, detailed=True)
    client.evaluate("dispatch(16); positions()")
    scripts = client.call("Profiler.takePreciseCoverage")["result"]
    hits = {f["functionName"]: f["ranges"][0]["count"] for s in scripts
            if s["url"].endswith("controllers.js") for f in s["functions"]}
    if hits.get("change42") != 1 or hits.get("render42") != 2:
        raise RuntimeError("Missing controller coverage")
    client.call("Profiler.stopPreciseCoverage")
    client.call("Profiler.disable")
    client.evaluate("loadMixed()")
    client.call("HeapProfiler.collectGarbage")
    client.evaluate("verifyMixed(); boundaries()")
    client.evaluate("liveness(); registerPressure(); deoptState()")
    client.evaluate("wasmTargets(); safepoints(); literalSlots()")
    check_snapshots(client)
    return out


class CDP:
    def __init__(self, endpoint):
        self.ws = websocket.create_connection(endpoint, timeout=30, suppress_origin=True)
        self.serial = 0
        self.targets = []

    def call(self, method, session=None, **params):
        self.serial += 1
        request = dict(method=method, params=params, id=self.serial)
        if session:
            request["sessionId"] = session
        self.ws.send(json.dumps(request))
        while True:
            msg = json.loads(self.ws.recv())
            if msg.get("id") == self.serial:
                if "error" in msg:
                    raise RuntimeError(msg["error"])
                return msg["result"]
            if msg.get("method") == "Inspector.targetCrashed":
                raise RuntimeError("Renderer crashed")
            if msg.get("method") == "Target.attachedToTarget":
                self.targets.append(msg["params"])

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


def renderer_private_kib(browser):
    # Forked renderers can retain --type=zygote in /proc/cmdline. Use CDP
    # to identify the browser's renderers, including any spare process.
    private = 0
    for proc in browser.call("SystemInfo.getProcessInfo")["processInfo"]:
        if proc["type"] != "renderer":
            continue
        try:
            rollup = Path("/proc") / str(proc["id"]) / "smaps_rollup"
            for line in rollup.read_text().splitlines():
                if line.startswith(("Private_Clean:", "Private_Dirty:")):
                    private += int(line.split()[1])
        except (ProcessLookupError, FileNotFoundError):
            continue
    if not private:
        raise RuntimeError("No renderer process found")
    return private


def measure(client, browser, workers):
    out = {"ready_private_KiB": renderer_private_kib(browser)}
    samples = client.evaluate("warmup()")
    for key in samples[0]:
        out["first_" + key] = samples[0][key]
        out["warm_" + key] = statistics.median(s[key] for s in samples[2:])
    client.evaluate("properties(); deopt(); locations()")
    out["tier_first_ms"] = client.evaluate("bench(tierup)")
    out.update(client.evaluate("wasmLoops()"))
    out["tier_warm_ms"] = client.evaluate("bench(tierup)")
    client.evaluate("grow()")
    times = []
    for i in range(5):
        client.evaluate(f"refresh({i})")
        client.evaluate("access(256*1024); render()")
        start = time.monotonic()
        client.call("HeapProfiler.collectGarbage")
        times.append((time.monotonic() - start)*1000)
    client.evaluate("refresh(5); retained = undefined; tierup(); hot.length = 0")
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
    out["base_private_KiB"] = renderer_private_kib(browser)
    out["workers_ms"] = client.evaluate(f"spawn({workers})")
    out["workers_private_KiB"] = renderer_private_kib(browser)
    out["per_worker_KiB"] = (out["workers_private_KiB"] - out["base_private_KiB"]) / workers
    client.evaluate("activate()")
    active = renderer_private_kib(browser)
    out["active_per_worker_KiB"] = (active - out["base_private_KiB"]) / workers
    client.evaluate("activate(2)")
    client.evaluate("workers.forEach(w => w.terminate()); properties(); locations()")
    client.check_debugger()
    client.evaluate("stacks()")
    return out


JOBS_WORKER = r"""
function jobWorker() {
  "use strict";
  const base = {delta: 3};
  const obj = Object.create(base);
  obj.x = 7;
  const token = {expected: 1};
  let change = false;
  function interrupt() {
    if (change) {
      change = false;
      base.delta = 0.25;
      obj.x = "fresh";
      gc();
    }
    return token;
  }
  function queuedKernel(input, i) {
    const pair = {input, i};
    const x = input.x, d = input.delta;
    const out = interrupt();
    if (pair.input !== input || pair.i !== i || out !== token)
      throw Error("bad state on resume");
    return x + d + i;
  }
  function checkWarm() {
    for (let i = 0; i < 1200; ++i) {
      if (queuedKernel(obj, i) !== 10 + i) throw Error("bad optimized value");
    }
  }
  onmessage = ({data}) => {
    if (data === 5) {
      checkWarm();
    } else if (data === 6) {
      // The hot function may now be ready for installation. Invalidate
      // dependencies and collect while the original frame is still live.
      checkWarm();
      change = true;
      if (queuedKernel(obj, 4) !== 14 || queuedKernel(obj, 4) !== "fresh0.254")
        throw Error("stale property or lost literal");
      gc();
    } else if (data === 7) {
      // Return control to the owner while additional jobs are queued.
      postMessage(data);
      for (let i = 0; i < 64; ++i) {
        const fn = new Function("o", "return o.x + " + i);
        for (let j = 0; j < 1200; ++j)
          if (fn(obj) !== 7+i) throw Error("bad worker job");
      }
      return;
    }
    postMessage(data);
  };
  postMessage(42);
}
"""


def measure_jobs(client, browser, workers):
    client.evaluate("check(typeof gc === 'function'); " + JOBS_WORKER)
    # Warm the unrelated main-thread JS activity used below.
    client.evaluate("access(256*8192)")
    out = {"spawn_ms": client.evaluate(f"spawn({workers}, jobWorker)")}
    start = renderer_private_kib(browser)
    out["event_ms"] = client.evaluate(
        "(async () => {const t=performance.now(); await activate(5);"
        "return performance.now()-t})()")
    # Workers stay idle while the main thread is busy. No worker messages
    # or inspector connections to them until we have sampled retained memory.
    client.evaluate("access(256*8192)")
    idle = renderer_private_kib(browser)
    out["idle_private_KiB"] = idle
    out["idle_growth_KiB_per_worker"] = (idle-start)/workers
    out["resume_ms"] = client.evaluate(
        "(async () => {const t=performance.now(); await activate(6);"
        "return performance.now()-t})()")
    client.evaluate("workers.splice(0).forEach(w => w.terminate())")
    # Exercise both races with shutdown: jobs still being executed and
    # completed results that may not receive another JS interrupt.
    client.evaluate(f"spawn({workers}, jobWorker)")
    client.evaluate("activate(5)")
    client.evaluate("access(256*8192)")
    client.evaluate("workers.splice(0, workers.length >> 1).forEach(w => w.terminate())")
    client.evaluate("activate(7)")
    client.evaluate("workers.splice(0).forEach(w => w.terminate())")
    client.call("HeapProfiler.collectGarbage")
    client.evaluate("properties(); render(); check(workers.length === 0)")
    return out


def measure_strings(client, browser, workers):
    client.evaluate(f"spawn({workers})")
    start_kib = renderer_private_kib(browser)
    out = {}
    for mode in (3, 4):
        duration = client.evaluate(f"""(async () => {{
          const start = performance.now();
          await activate({mode});
          return performance.now() - start;
        }})()""")
        phase = "build" if mode == 3 else "reuse"
        out[phase + "_ms"] = duration
        out[phase + "_growth_KiB"] = renderer_private_kib(browser) - start_kib
    client.evaluate("workers.forEach(w => w.terminate())")
    return out


def run(release, workers, ignition, strings=False, *, codegen=None, jobs=False,
        log=subprocess.DEVNULL):
    with tempfile.TemporaryDirectory(prefix="vb-v8-") as tmp:
        page = Path(tmp) / "bench.html"
        page.write_text(ignition_page() if ignition or codegen else PAGE)
        if ignition:
            (Path(tmp) / "mixed.js").write_text(mixed_script())
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=tmp, XDG_CONFIG_HOME=tmp,
                   VIMBROWSER_IPC=tmp+"/ipc.sock")
        cmd = ["./vimbrowser", "--disable-gpu", "--profile-dir="+tmp,
               f"--remote-debugging-port={port}"]
        if jobs:
            cmd.append("--js-flags=--expose-gc --max-opt=2 "
                       "--invocation-count-for-maglev=500")
        if codegen:
            tier = ("--no-maglev --invocation-count-for-turbofan=500"
                    if codegen == "turbofan" else
                    "--max-opt=2 --invocation-count-for-maglev=500")
            cmd.append("--js-flags=--no-concurrent-recompilation --no-concurrent-osr "
                       "--turbo-verify-allocation --trace-deopt --expose-gc "
                       "--trace-zone-stats --zone-stats-tolerance=1 "
                       "--wasm-tiering-budget=1000 " + tier)
        start = time.monotonic()
        proc = subprocess.Popen([*cmd, page.as_uri()], cwd=release,
                                start_new_session=True, env=env,
                                stdout=log, stderr=log)
        try:
            client = connect(proc, port, page.as_uri())
            startup = (time.monotonic()-start)*1000
            try:
                if codegen:
                    client.evaluate('check(typeof gc === "function"); safepoints()')
                    client.evaluate("literalSlots(); deoptState(); registerPressure()")
                    client.evaluate("liveness(); wasmTargets()")
                    check_snapshots(client)
                    return {}
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version",
                                            timeout=2) as f:
                    browser = CDP(json.load(f)["webSocketDebuggerUrl"])
                try:
                    if ignition:
                        result = measure_ignition(client, browser)
                    elif jobs:
                        result = measure_jobs(client, browser, workers)
                    elif strings:
                        result = measure_strings(client, browser, workers)
                    else:
                        result = measure(client, browser, workers)
                    return dict(page_ready_ms=startup, **result)
                finally:
                    browser.ws.close()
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


def verify_codegen(release, tier):
    expected = "<Code TURBOFAN_JS>" if tier == "turbofan" else "<Code MAGLEV>"
    peaks = dict.fromkeys(("instruction-zone", "register-allocation-zone",
                           "codegen-zone", "maglev-compilation-job-zone"), 0)
    lazy = slots = wasm = 0
    with tempfile.TemporaryFile() as trace:
        run(release, 0, False, codegen=tier, log=trace)
        trace.seek(0)
        for raw in trace:
            line = raw.decode(errors="replace")
            if "kind: deopt-lazy," in line and "JSFunction patchSafepoints " in line:
                if expected not in line:
                    raise RuntimeError(f"Unexpected tier for lazy deopt: {line}")
                lazy += 1
            if "kind: deopt-lazy," in line and "JSFunction restoreSlots " in line:
                slots += 1
            if "type: Wasm): begin. deoptimizing wasm-function[2]" in line:
                wasm += 1
            if not line.startswith('{"type": "v8-zone-trace"'):
                continue
            try:
                zones = json.loads(line)["stats"]["zones"]
            except json.JSONDecodeError:
                # Output from multiple processes may interleave.
                continue
            for zone in zones:
                name = zone["name"]
                if name in peaks:
                    peaks[name] = max(peaks[name], zone["used"])
    if not lazy:
        raise RuntimeError(f"No {tier} lazy deopt seen in patchSafepoints")
    key = "codegen-zone" if tier == "turbofan" else "maglev-compilation-job-zone"
    if not peaks[key]:
        raise RuntimeError(f"No {key} trace recorded")
    # Wasm tier-up runs in the background and may finish after the table
    # changes. Report observed deopts separately from the result checks.
    return dict(lazy_deopts=lazy, literal_deopts=slots, wasm_deopts=wasm,
                **{name + "_peak_B": value for name, value in peaks.items()})


def summarize(release, raw):
    median = {key: statistics.median(r[key] for r in raw) for key in raw[0]}
    mad = {key: statistics.median(abs(r[key] - value) for r in raw)
           for key, value in median.items()}
    sizes = {f.name: f.stat().st_size for f in release.iterdir()
             if f.name == "libcef.so" or f.suffix == ".bin"}
    return dict(sizes_B=sizes, median=median, mad=mad, samples=raw)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--workers", type=int, default=32)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--ignition", action="store_true")
    mode.add_argument("--strings", action="store_true")
    mode.add_argument("--jobs", action="store_true")
    mode.add_argument("--codegen", choices=("turbofan", "maglev"))
    args = parser.parse_args()
    if min(args.runs, args.workers) < 1:
        parser.error("runs and workers must be positive")
    releases = {"candidate": args.build.resolve() / "Release"}
    if args.baseline:
        releases["baseline"] = args.baseline.resolve() / "Release"
    samples = {name: [] for name in releases}
    for i in range(args.runs):
        order = list(releases) if i % 2 else reversed(releases)
        for name in order:
            if args.codegen:
                sample = verify_codegen(releases[name], args.codegen)
            else:
                sample = run(releases[name], args.workers, args.ignition,
                             args.strings, jobs=args.jobs)
            samples[name].append(sample)
    result = {name: summarize(release, samples[name]) for name, release in releases.items()}
    if args.baseline:
        result["delta"] = {key: value-result["baseline"]["median"][key]
                           for key, value in result["candidate"]["median"].items()}
    if args.codegen:
        result["codegen"] = args.codegen
    result["workers"] = 0 if args.ignition or args.codegen else args.workers
    print(json.dumps(result, indent=2))
