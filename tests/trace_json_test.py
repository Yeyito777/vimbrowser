#!/usr/bin/env python3
"""Check that the browser's trace export gives the JSON trace_processor gave.

python3 tests/trace_json_test.py build-ci/Release/vimbrowser \\
    backend/chromium/out/Release_GN_x64/vimbrowser_trace_json_check

Records proto traces over CDP: a page load with input, a DevTools performance
recording, a JS profile, media and WebRTC, network, memory dumps, layer and
frame snapshots, a ring buffer, a full buffer and a startup trace. Then it
converts each one with both exporters, whole and damaged (packets lost, swapped,
repeated, or the start missing, with and without its clock snapshots), and
compares the events one by one.
--traces DIR keeps the traces there, or uses those that it already has.

Allowed to differ:
- the order of the process and thread names;
- mapping_id, a row number in trace_processor's database. Each old number has to
  become the same new number throughout a trace;
- the statistics in the metadata: only those that are not zero are written, and
  not those about trace_processor itself or about packets we never record.
  Errors in the arguments or the track of an event that has no place in the JSON
  don't count.
"""
import argparse
import base64
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import http.server
import json
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile
import threading
import time
import urllib.request

SWITCHES = ("--use-gl=angle", "--use-angle=swiftshader", "--disable-audio-output",
            "--autoplay-policy=no-user-gesture-required",
            "--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream")
IGNORED_STATS = {"guess_trace_type_duration_ns", "parse_trace_duration_ns",
                 "clock_sync_cache_miss", "config_write_into_file_no_flush",
                 "config_write_into_file_discard", "interned_data_tokenizer_errors"}
IGNORED_KINDS = ("stackprofile_", "legacy_v8_cpu_profile_")
MERGED_KINDS = ("clock_sync_failure", "track_event_")
# Not counted for an event that has no place in the JSON.
FEWER_KINDS = ("track_event_", "track_hierarchy_missing_uuid")

PAGE = """<!doctype html><meta charset=utf-8><title>Trace</title>
<style>.a{animation:m 1s infinite alternate}@keyframes m{to{transform:translateX(200px)}}
#log{height:200px;overflow:auto}</style>
<div class=a>é</div><input id=i><button id=b>go</button><div id=log></div>
<canvas id=c width=320 height=180></canvas><video id=v muted loop></video>
<script>
const fib = k => k < 2 ? k : fib(k - 1) + fib(k - 2);
let n = 0;
function tick() {
  document.body.style.background = `rgb(${++n % 200},90,30)`;
  performance.mark('mark-' + n, {detail: {n, t: ['a', 1.5, null]}});
  if (n % 10 == 0) {
    performance.measure('me"asure \\u{1F600}', 'mark-' + (n - 1));
    console.time('x' + n); fib(20); console.timeEnd('x' + n);
    console.timeStamp('stamp', performance.now() - 5, performance.now(), 'track', 'group', 'primary');
  }
  if (n % 20 == 0) {
    const row = document.createElement('div');
    row.textContent = 'row ' + n; log.append(row); row.offsetHeight;
    setTimeout(() => log.scrollTop += 20, 5);
    fetch('/data?' + n).then(r => r.text());
    requestIdleCallback(() => fib(10));
  }
  const x = c.getContext('2d');
  x.fillStyle = `hsl(${n},80%,50%)`; x.fillRect(0, 0, 320, 180);
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
b.onclick = () => b.textContent += '!';
i.oninput = () => fib(18);
const worker = new Worker(URL.createObjectURL(new Blob([
  'onmessage=()=>{let q=0;for(let j=0;j<1e6;j++)q+=j;postMessage(q)}'])));
worker.onmessage = () => setTimeout(() => worker.postMessage(1), 50);
worker.postMessage(1);
async function media() {
  const osc = new AudioContext(), o = osc.createOscillator(); o.connect(osc.destination); o.start();
  const rec = new MediaRecorder(c.captureStream(30), {mimeType: 'video/webm;codecs=vp8'}), parts = [];
  rec.ondataavailable = e => parts.push(e.data);
  rec.start(); await new Promise(r => setTimeout(r, 1500)); rec.stop();
  await new Promise(r => rec.onstop = r);
  v.src = URL.createObjectURL(new Blob(parts)); v.play();
  const all = await navigator.mediaDevices.getUserMedia({audio: true, video: true});
  const p = new RTCPeerConnection, q = new RTCPeerConnection;
  p.onicecandidate = e => q.addIceCandidate(e.candidate);
  q.onicecandidate = e => p.addIceCandidate(e.candidate);
  all.getTracks().forEach(t => p.addTrack(t, all));
  await p.setLocalDescription(); await q.setRemoteDescription(p.localDescription);
  await q.setLocalDescription(); await p.setRemoteDescription(q.localDescription);
}
async function webgl() {
  const g = document.createElement('canvas').getContext('webgl'); document.body.append(g.canvas);
  for (;;) { g.clearColor(Math.random(), 0, 0, 1); g.clear(g.COLOR_BUFFER_BIT); await new Promise(requestAnimationFrame); }
}
</script><iframe src="/frame"></iframe><iframe src="http://localhost:PORT/frame"></iframe>"""
FRAME = """<!doctype html>frame<script>
setInterval(() => { const a = []; for (let i = 0; i < 1e4; i++) a.push({i}); document.title = a.length; }, 40)
</script>"""

DEVTOOLS = """devtools.timeline v8.execute toplevel blink.console blink.user_timing latencyInfo loading
navigation cppgc v8 disabled-by-default-devtools.timeline disabled-by-default-devtools.timeline.frame
disabled-by-default-devtools.timeline.stack disabled-by-default-devtools.timeline.invalidationTracking
disabled-by-default-devtools.screenshot disabled-by-default-devtools.v8-source-rundown
disabled-by-default-v8.cpu_profiler disabled-by-default-v8.inspector disabled-by-default-v8.compile
disabled-by-default-layout_shift.debug""".split()
PROFILE = """disabled-by-default-v8.cpu_profiler disabled-by-default-v8.cpu_profiler.hires v8 v8.execute
disabled-by-default-v8.gc disabled-by-default-v8.gc_stats disabled-by-default-v8.runtime_stats""".split()
MEDIA = """media gpu viz cc audio webrtc webaudio disabled-by-default-webaudio.audionode
disabled-by-default-gpu.service disabled-by-default-mediastream ipc mojom base browser ui views input
benchmark rail""".split()
NETWORK = """netlog disabled-by-default-net disabled-by-default-netlog net ServiceWorker loading navigation
browser content ipc toplevel.flow mojom disabled-by-default-network blink.resource blink.net scheduler
sequence_manager""".split()


class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        body = ("x" * 3000 if self.path.startswith("/data") else FRAME if self.path == "/frame"
                else PAGE.replace("PORT", str(self.server.server_port))).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except OSError:
            pass


class Recorder:
    """A CDP connection that records traces of a disposable browser."""

    def __init__(self, browser, port, directory):
        import websocket
        with urllib.request.urlopen(
                f"http://127.0.0.1:{browser.port}/json/version", timeout=5) as r:
            address = json.load(r)["webSocketDebuggerUrl"]
        self.browser, self.port, self.directory = browser, port, directory
        self.socket = websocket.create_connection(address, timeout=60, suppress_origin=True)
        self.count, self.events = 0, []
        page = next(t for t in self.call("Target.getTargets")["targetInfos"]
                    if t["type"] == "page" and "/first" in t["url"])
        self.page = self.call("Target.attachToTarget", targetId=page["targetId"],
                              flatten=True)["sessionId"]
        self.categories = self.call("Tracing.getCategories")["categories"]

    def call(self, method, session=None, **params):
        self.count += 1
        message = dict(id=self.count, method=method, params=params)
        if session:
            message["sessionId"] = session
        self.socket.send(json.dumps(message))
        while True:
            reply = json.loads(self.socket.recv())
            if reply.get("id") == self.count:
                if "error" in reply:
                    raise RuntimeError((method, reply["error"]))
                return reply["result"]
            self.events.append(reply)

    def event(self, method):
        while True:
            for event in self.events:
                if event.get("method") == method:
                    self.events.remove(event)
                    return event["params"]
            self.events.append(json.loads(self.socket.recv()))

    def js(self, code):
        self.call("Runtime.evaluate", self.page, expression=code)

    def use(self, times=12):
        """Move, click, type and scroll."""
        for k in range(times):
            try:
                for kind in ("mouseMoved", "mousePressed", "mouseReleased"):
                    self.call("Input.dispatchMouseEvent", self.page, type=kind, x=40 + 9 * k,
                              y=40, button="left", clickCount=1)
                self.call("Input.dispatchKeyEvent", self.page, type="char", text="a")
                self.call("Input.dispatchMouseEvent", self.page, type="mouseWheel", x=60, y=100,
                          deltaX=0, deltaY=30)
            except RuntimeError:  # The page is being replaced.
                pass
            time.sleep(0.05)

    def tab(self, host):
        self.browser.json("open-background-tab", f"http://{host}:{self.port}/other")

    def record(self, name, work, include=(), exclude=("*",), session=None, **config):
        self.call("Tracing.start", session, transferMode="ReturnAsStream", streamFormat="proto",
                  traceConfig=dict(includedCategories=list(include),
                                   excludedCategories=list(exclude), **config))
        work()
        self.call("Tracing.end", session)
        stream = self.event("Tracing.tracingComplete")["stream"]
        with open(self.directory / f"{name}.pb", "wb") as file:
            while True:
                part = self.call("IO.read", session, handle=stream, size=1 << 20)
                file.write(base64.b64decode(part["data"]) if part.get("base64Encoded")
                           else part["data"].encode("latin1"))
                if part["eof"]:
                    break
        self.call("IO.close", session, handle=stream)


def record_page(r):
    r.record("load", lambda: (r.tab("localhost"), r.use(), time.sleep(1.5)), exclude=())
    r.record("devtools", lambda: (r.use(), time.sleep(.5), r.call("Page.reload", r.page),
                                  time.sleep(2)), DEVTOOLS, session=r.page)
    r.record("profile", lambda: (r.js("for (let q = 0; q < 30; q++) fib(22)"), time.sleep(.5)),
             PROFILE, session=r.page)


def record_memory(r):
    dumps = {"triggers": [{"mode": "detailed", "periodic_interval_ms": 1500},
                          {"mode": "light", "periodic_interval_ms": 500}]}
    r.record("memory", lambda: (r.tab("localhost"), time.sleep(3)),
             ("disabled-by-default-memory-infra", "v8"), memoryDumpConfig=dumps)
    r.record("ring", lambda: (r.use(), time.sleep(2)), ("*",), exclude=(),
             recordMode="recordContinuously", traceBufferSizeInKb=700)
    r.record("full", lambda: (r.use(), time.sleep(1)), ("*",), exclude=(),
             recordMode="recordUntilFull", traceBufferSizeInKb=900)


def record_media(r):
    r.js("media(); webgl(); 0")
    time.sleep(3)
    r.record("media", lambda: time.sleep(2), MEDIA)
    r.record("network", lambda: (r.tab("127.0.0.1"), time.sleep(1), r.tab("localhost"),
                                 time.sleep(1)), NETWORK)


def record_everything(r):
    # The scheduler of a page where nothing has happened for a while.
    time.sleep(3)
    r.record("idle", lambda: time.sleep(.2), ["disabled-by-default-renderer.scheduler.debug"])
    r.record("sampling", lambda: (r.use(), time.sleep(.5)),
             ("disabled-by-default-cpu_profiler", "toplevel", "disabled-by-default-system_stats"))
    # Whole pictures would make these traces huge.
    known = [c for c in r.categories if not re.search("memory-infra|skia|picture", c)]
    snapshots = [c for c in known if re.search("cc.debug|layer|quads|viz|layout", c)]
    r.record("everything", lambda: (r.tab("localhost"), r.use(6), time.sleep(.5)),
             [c for c in known if c not in snapshots], traceBufferSizeInKb=200000)
    r.record("snapshots", lambda: time.sleep(.5), ["cc", *snapshots], traceBufferSizeInKb=200000)


def record(binary, directory):
    from engine_harness import launch, until

    def browse(work, *switches):
        with launch(binary, url=f"http://127.0.0.1:{port}/first",
                    switches=(*SWITCHES, *switches), gpu=True) as browser:
            until(lambda: browser.json("status")["title"] == "Trace", "page", 40)
            work(browser)

    startup = directory / "startup.pb"

    def record_startup(_):
        until(lambda: startup.exists() and startup.stat().st_size, "startup trace", 40)
        size = -1  # It is there before all of it is written.
        while size != (size := startup.stat().st_size):
            time.sleep(1)

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site) as server:
        port = server.server_port
        threading.Thread(target=server.serve_forever, daemon=True).start()
        with ThreadPoolExecutor(2) as pool:
            jobs = [pool.submit(browse, lambda b, f=f: f(Recorder(b, port, directory)))
                    for f in (record_page, record_memory, record_media, record_everything)]
            jobs.append(pool.submit(
                browse, record_startup, "--trace-startup", f"--trace-startup-file={startup}",
                "--trace-startup-format=proto", "--trace-startup-duration=5"))
            for job in jobs:
                job.result()
        server.shutdown()


def read_varint(data, at):
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 127) << shift
        shift += 7
        if byte < 128:
            return value, at


def varint(value):
    out = bytearray()
    while value > 127:
        out.append(value & 127 | 128)
        value >>= 7
    out.append(value)
    return bytes(out)


def packets(data):
    at = 0
    while at < len(data):
        _, at = read_varint(data, at)
        size, at = read_varint(data, at)
        yield data[at:at + size]
        at += size


def numbers(packet):
    """The fields that a packet has, with the value of those that are varints."""
    at, found = 0, {}
    while at < len(packet):
        tag, at = read_varint(packet, at)
        value, wire = None, tag & 7
        if wire == 0:
            value, at = read_varint(packet, at)
        elif wire == 2:
            size, at = read_varint(packet, at)
            at += size
        else:
            at += 8 if wire == 1 else 4
        found[tag >> 3] = value
    return found


def damaged(kind, data):
    pick = random.Random(kind)
    whole = list(packets(data))
    if len(whole) > 9000:  # Keep these short: how it starts, a piece and the end.
        at = pick.randrange(3000, len(whole) - 5500)
        whole = whole[:3000] + whole[at:at + 5000] + whole[-500:]
    if kind == "dropped":
        whole = [p for p in whole if pick.random() > .03]
    elif kind == "lost":  # The service marks the packet after a loss.
        kept, lost = [], set()
        for packet in whole:
            writer = numbers(packet).get(10)  # trusted_packet_sequence_id
            if pick.random() < .02:
                lost.add(writer)
                continue
            if writer in lost:  # previous_packet_dropped
                packet += varint(42 << 3) + b"\x01"
                lost.remove(writer)
            kept.append(packet)
        whole = kept
    elif kind == "swapped":
        for _ in range(len(whole) // 50):
            i = pick.randrange(len(whole))
            j = min(len(whole) - 1, i + pick.randint(1, 40))
            whole[i], whole[j] = whole[j], whole[i]
    elif kind == "repeated":
        whole = [p for packet in whole for p in [packet] * (2 if pick.random() < .02 else 1)]
    elif kind == "clockless":  # The only full clock snapshot is at the end.
        whole = whole[len(whole) // 3:]
    elif kind == "headless":  # Without the first third, but for the clock snapshots.
        third = len(whole) // 3
        whole = [p for p in whole[:third] if 6 in numbers(p)] + whole[third:]
    return b"".join(b"\x0a" + varint(len(p)) + p for p in whole)


def load(path):
    numbers = {}
    text = re.sub(r'"mapping_id":(\d+)',
                  lambda m: f'"mapping_id":{numbers.setdefault(m[1], len(numbers))}',
                  path.read_text(errors="surrogateescape"))
    trace = json.loads(text, strict=False)
    events = trace["traceEvents"]
    names = next((i for i, e in enumerate(events) if e["ph"] != "M"), len(events))
    events[:names] = sorted(events[:names], key=lambda e: json.dumps(e, sort_keys=True))
    return events, trace["metadata"]


def summed(stats):
    """The statistics that matter. The new exporter has fewer kinds of errors."""
    out = Counter()
    for name, value in stats.items():
        if value and name not in IGNORED_STATS and not name.startswith(IGNORED_KINDS):
            if isinstance(value, (list, dict)):  # One for each buffer or writer.
                name, value = f"{name} {json.dumps(value, sort_keys=True)}", 1
            kind = next((k for k in MERGED_KINDS if name.startswith(k)), name)
            out[kind] += value
    return out


def compare(name, old, new):
    (events, metadata), (new_events, new_metadata) = load(old), load(new)
    for i, (a, b) in enumerate(zip(events, new_events)):
        assert a == b, f"{name}: event {i} is\n{json.dumps(b)[:2000]}\nnot\n{json.dumps(a)[:2000]}"
    assert len(events) == len(new_events), (name, len(events), len(new_events))
    stats, new_stats = (m.pop("trace_processor_stats", {}) for m in (metadata, new_metadata))
    assert metadata == new_metadata, (name, metadata, new_metadata)
    stats, new_stats = summed(stats), summed(new_stats)
    different = {k: (stats[k], new_stats[k]) for k in stats.keys() | new_stats.keys()
                 if stats[k] != new_stats[k]
                 and not (k in FEWER_KINDS and new_stats[k] < stats[k])}
    assert not different, (name, different)
    return Counter(e["ph"] for e in events)


def convert(check, which, trace, output, *label):
    result = subprocess.run([check, which, trace, output, *label], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, errors="replace", timeout=120)
    return result.returncode, result.stdout.strip().splitlines()[-1:]


def check_trace(check, trace, kind, tmp):
    name = f"{trace.stem}-{kind}"
    old, new, source = tmp / f"{name}.old", tmp / f"{name}.new", trace
    if kind not in ("whole", "events"):
        source = tmp / f"{name}.pb"
        source.write_bytes(damaged(kind, trace.read_bytes()))
    label = ["traceEvents"] if kind == "events" else []
    old_code, old_said = convert(check, "old", source, old, *label)
    new_code, new_said = convert(check, "new", source, new, *label)
    assert new_code == 0, (name, new_code, new_said)
    if old_code < 0:  # It crashes on some of these.
        return name, None, "trace_processor crashed, nothing to compare"
    assert old_code == 0, (name, old_code, old_said)
    if label:
        for path in (old, new):
            path.write_text('{"traceEvents":[' + path.read_text(errors="surrogateescape")
                            + '],"metadata":{}}', errors="surrogateescape")
    phases = compare(name, old, new)
    for path in {old, new, source} - {trace}:
        path.unlink()
    return name, phases, f"{sum(phases.values())} events, {old_said[0]}, {new_said[0]}"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", help="the browser that records the traces")
    parser.add_argument("check", help="vimbrowser_trace_json_check")
    parser.add_argument("--traces", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vb-trace-json-") as tmp:
        tmp = Path(tmp)
        directory = args.traces or tmp / "traces"
        directory.mkdir(parents=True, exist_ok=True)
        if not any(directory.glob("*.pb")):
            record(args.binary, directory.resolve())
        jobs = [(trace, kind) for trace in sorted(directory.glob("*.pb"))
                for kind in ("whole", "events", "dropped", "lost", "swapped", "repeated", "headless",
                             "clockless")]
        phases, compared = Counter(), 0
        with ThreadPoolExecutor(min(6, os.cpu_count())) as pool:
            for name, found, text in pool.map(
                    lambda job: check_trace(args.check, *job, tmp), jobs):
                print(f"{name}: {text}", flush=True)
                compared += found is not None
                phases.update(found or {})
    # Slices, instants, metadata, async and legacy async, flows, counters,
    # objects, samples and memory dumps all have rules of their own.
    missing = set("XIMbens fNDOPvC".replace(" ", "")) - phases.keys()
    if not args.traces:
        assert not missing, f"no events of the phases {missing} in the traces"
    print(f"PASS {compared} of {len(jobs)} conversions compared, phases {dict(phases)}")


if __name__ == "__main__":
    main()
