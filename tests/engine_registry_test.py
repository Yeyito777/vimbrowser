#!/usr/bin/env python3
"""Exercise frame-scoped binders and measure the browser cost of an iframe.

Linux, Xvfb, python3-websocket. Stays on local origins and fake media devices.
Run python3 tests/engine_registry_test.py build-ci/Release/vimbrowser
or add --compare /path/to/reference/vimbrowser --pairs 7 for paired samples.
--kind empty isolates the inherited initial document. srcdoc and http create
browser-committed documents. --hidden separates them from visible painting.
"""
import argparse
import http.server
import json
from pathlib import Path
import statistics
import threading

from engine_harness import launch, until


# Return data from the frame itself. The same URL in another BrowserContext
# must start with an empty cache even if the first has already written an entry.
PAGE = r"""<!doctype html><meta charset=utf-8><title>Registry fixture</title>
<body><script>
async function probe(key, capture) {
  const cache = await caches.open("per-profile");
  const previous = await cache.match("/value");
  const locks = await navigator.locks.request("read", lock => lock.name);
  const root = await navigator.storage.getDirectory();
  const handle = await root.getFileHandle("probe", {create:true});
  const file = await handle.getFile();
  const db = await new Promise((resolve,reject) => {
    const req = indexedDB.open('frame',1);
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
  db.close();
  const disk = await new Promise((ok, no) =>
      webkitRequestFileSystem(TEMPORARY, 1024, ok, no));
  const entry = await new Promise((ok, no) =>
      disk.root.getFile("legacy", {create:true}, ok, no));
  const legacy = await new Promise((ok, no) => entry.file(ok,no));
  const devices = await navigator.mediaDevices.enumerateDevices();
  const media = devices.map(d => d.kind);
  const perm = await navigator.permissions.query({name:"camera"});
  const result = {key, locks, file:file.name, legacy:legacy.name, previous:previous ? await previous.text() : null,
                  origin:location.origin, camera:perm.state, media};
  await cache.put("/value", new Response(key));
  if (capture) {
    const stream = await navigator.mediaDevices.getUserMedia({video:true});
    const track = stream.getVideoTracks()[0];
    result.video = [track.readyState, track.getSettings().width];
    stream.getTracks().forEach(t => t.stop());
  }
  return result;
}
function ask(url, key, capture) {
  const f = document.createElement('iframe');
  f.src = url + '?owner=' + key;
  f.allow = "camera; microphone";
  return new Promise((resolve,reject) => {
    function got(e) {
      if (e.source !== f.contentWindow || e.origin !== new URL(url).origin) return;
      removeEventListener('message', got);
      f.remove();
      resolve(e.data);
    }
    addEventListener('message',got);
    f.onload = () => f.contentWindow.postMessage({key,capture},new URL(url).origin);
    document.body.append(f);
  });
}
onmessage = async e => {
  if (parent === self || e.source !== parent) return;
  try {
    parent.postMessage(await probe(e.data.key,e.data.capture),e.origin);
  } catch(err) {
    parent.postMessage({error:String(err)},e.origin);
  }
};
async function denied() {
  const f = document.createElement('iframe');
  f.sandbox = "allow-scripts";
  f.srcdoc = '<script>navigator.storage.getDirectory().then(' +
    '()=>parent.postMessage("leaked","*"), e=>parent.postMessage(e.name,"*"))<\/script>';
  return new Promise(resolve => {
    function got(e) {
      if (e.source !== f.contentWindow || e.origin !== "null") return;
      removeEventListener('message',got);
      f.remove();
      resolve(e.data);
    }
    addEventListener('message',got);
    document.body.append(f);
  });
}
async function makeFrames(n, kind = "srcdoc") {
  const start = performance.now();
  const group = document.createDocumentFragment();
  const jobs = Array.from({length:n},(_,i) => new Promise((resolve,reject) => {
    const f = document.createElement("iframe");
    if (kind === "srcdoc") f.srcdoc = "<p>" + i;
    if (kind === "http") f.src = "/leaf/" + i;
    f.onload = () => {
      const doc = f.contentDocument;
      const ok = kind === "empty" ? doc?.URL === "about:blank" :
                 doc?.body?.textContent.trim() === String(i);
      if (ok) resolve(); else reject(Error("bad frame "+i));
    };
    group.appendChild(f);
  }));
  document.body.append(group);
  await Promise.all(jobs);
  await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
  return {count:window.length,ms:performance.now()-start};
}
</script>""".encode()


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        content = PAGE
        if self.path.startswith("/leaf/") and self.path[6:].isdigit():
            content = ("<p>" + self.path[6:]).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)


def result(b, tab, expression):
    b.js(tab, f"window.done=null;({expression}).then(v=>window.done={{ok:v}},"
              "e=>window.done={error:String(e)});true")
    data = json.loads(until(lambda: b.js(tab, "window.done && JSON.stringify(window.done)"),
                            expression, timeout=35))
    assert "ok" in data and "error" not in data["ok"], data
    return data["ok"]


def private_memory(b):
    vals = {}
    root = Path(f"/proc/{b.process.pid}")
    for name in ("smaps_rollup", "status"):
        for line in (root / name).read_text().splitlines():
            key, _, v = line.partition(":")
            if key in {"Private_Clean", "Private_Dirty", "RssAnon"}:
                vals[key] = int(v.split()[0])
    return vals["RssAnon"], vals["Private_Dirty"] + vals["Private_Clean"]


def check_services(b, tab, origin, profile):
    other = origin.replace("127.0.0.1", "localhost")
    for address in (origin, other):
        for turn in range(2):
            key = profile + str(turn)
            grab = address == origin and turn == 1
            d = result(b, tab, f"ask('{address}/child','{key}',{json.dumps(grab)})")
            assert d["key"] == key and d["origin"] == address, d
            assert d["locks"] == "read" and d["file"] == "probe" and d["legacy"] == "legacy", d
            assert d["previous"] == (None if not turn else profile + "0"), d
            if grab:
                assert "videoinput" in d["media"] and d["video"][0] == "live", d
                assert d["video"][1] > 0, d
    assert result(b, tab, "denied()") == "SecurityError"


def ready(b, tab):
    return until(lambda: b.js(tab, "typeof ask === 'function' && document.readyState==='complete'"),
                 "local document")


def run(exe, url, count, services, kind, hidden):
    flags = ["--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream"]
    with launch(exe, url=url, switches=flags) as b:
        tab = b.json("tabs")["active_tabid"]
        ready(b, tab)
        # Warm IPC, page creation and the first dispatch before counting.
        if hidden:
            b.js(tab, "document.head.appendChild(document.createElement('style'))"
                      ".textContent='iframe{display:none}';true")
        assert result(b, tab, f"makeFrames(2,'{kind}')")["count"] == 2
        b.js(tab, "document.body.replaceChildren();true")
        until(lambda: b.js(tab, "window.length===0"), "warm frames detached")
        before = private_memory(b)
        d = result(b, tab, f"makeFrames({count},'{kind}')")
        assert d["count"] == count, d
        after = private_memory(b)
        b.js(tab, "document.body.replaceChildren();true")
        until(lambda: b.js(tab, "window.length===0"), "all frames detached")
        d.update(anon_growth_kib=after[0] - before[0], private_growth_kib=after[1] - before[1])
        if services:
            check_services(b, tab, url, "default")
            b.ipc("open-focus-context-tab", "isolated", url)
            other = until(lambda: (x if (x := b.json("tabs")["active_tabid"]) != tab else None),
                          "context tab")
            ready(b, other)
            check_services(b, other, url, "isolated")
            assert result(b, tab, "probe('after',false)")["previous"] == "default1"
        return d


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("binary")
    ap.add_argument("--compare")
    ap.add_argument("--frames", type=int, choices=range(2, 801), metavar="N", default=256)
    ap.add_argument("--pairs", type=int, default=1)
    ap.add_argument("--kind", choices=("empty", "srcdoc", "http"), default="srcdoc")
    ap.add_argument("--hidden", action="store_true")
    args = ap.parse_args()
    if args.pairs < 1:
        ap.error("--pairs must be positive")
    order = [("reference", args.compare), ("candidate", args.binary)] if args.compare else [
        ("candidate", args.binary)]
    samples = {name: [] for name, _ in order}
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            for i in range(args.pairs):
                for name, exe in order:
                    d = run(exe, f"http://127.0.0.1:{server.server_port}", args.frames,
                            i == 0, args.kind, args.hidden)
                    samples[name].append(d)
                    print(json.dumps({"run": i, "name": name, "kind": args.kind, **d}), flush=True)
                order.reverse()
        finally:
            server.shutdown()
            worker.join()
    for name, rows in samples.items():
        print(json.dumps({"median": name, "kind": args.kind, "hidden": args.hidden, **{
            k: statistics.median(r[k] for r in rows) for k in rows[0]}}))


if __name__ == "__main__":
    main()
